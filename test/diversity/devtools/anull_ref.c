// DEVELOPMENT TOOL. Not part of piHPSDR - see README.md.
//
// anull_ref: run WDSP 2.20's Adaptive Null Estimator (wdsp/anull.c) over a
// .divc capture and write its weight series in run_ref's CSV format, so
// that py/score_wideband.py and py/score_level.py score it exactly as they
// score our engine. This is the "another combiner" use of the estimator
// (WDSP Guide 8.7.6): its multipliers, applied the way receiver.c combines,
// out = arm0 + w * arm1, with w = W1 / W0 (the ratio the Guide gives for a
// combiner that weights one stream only; W0 is 1 unless combining).
//
//   anull_ref CAPTURE.divc --out RUN.csv [--mode floor|passband|nnr]
//             [--combine] [--acquire SECONDS]... [--tau S] [--cohmin C]
//             [--guard HZ] [--half HZ] [--hold FROM TO]... [--premium]
//             [--no-cw-band]
//
// Every estimator setting the radio's WDSP Null dialog (LC-083) offers:
// --guard and --half are SetEXTANULLEstBand's two (WDSP's 1500 and 60000
// when not given); --hold freezes the weights from FROM to TO seconds;
// --premium takes the Premium NNR model (slots 1/3, not 0/2);
// --no-cw-band gives the passband modes the operator's CW filter rather
// than NNR's 200-3000 Hz band (the dialog's "CW: 200-3000 Hz band" off).
//
// The passband is the RX filter in the estimator's own convention, which
// is the engine's: a filter edge s maps to bin -(s + frame_off), so
// SetEXTANULLPassband(flo + fo, fhi + fo) with SetEXTANULLShift(fo), fo
// being div_frame_off() (the offset, moved by the sidetone in CW). These
// are exactly the bins score_wideband.py takes for the passband.
//
// Console behaviour, as Guide 8.7.5 asks of one: the passband and shift
// follow the recorded filter block by block; flush on a step attenuator
// change (antenna-like) or a retune of 100 kHz or more (band-like). A
// smaller retune is left to the estimator, which restarts itself when the
// paths change. NNR slot: 2 in CWL/CWU, 0 otherwise (3 and 1 with
// --premium).
//
// Feeding is deterministic: the estimator drops a frame whose worker is
// still busy, so each transform's worth of samples is fed and then the
// tool waits for info[7] (frames) to count it. A run is repeatable to the
// bit, unlike run_ref (see README).
//
// Extra CSV columns after run_ref's: the estimator's state, coherence,
// depth, applied and passband change (dB), delay (us), sync events,
// dropped frames, restarts, and the reference weight W0.
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>

#include "diversity_capture.h"
#include "anull.h"

#define MODE_CWL 3   // mode.h: modeLSB, modeUSB, modeDSB, modeCWL, modeCWU
#define MODE_CWU 4
#define MAX_ACQ  64

static double info[ANULL_INFO_SIZE];

static void wait_frame(double before) {
  for (int waited = 0;; waited++) {
    GetEXTANULLInfo(0, info);

    if (info[ANULL_INFO_FRAMES] > before) { return; }

    if (waited > 250000) {   // 5 s at 20 us
      fprintf(stderr, "anull_ref: the estimator's worker did not process a frame in 5 s\n");
      exit(1);
    }

    usleep(20);
  }
}

static void usage(const char *p) {
  fprintf(stderr, "usage: %s CAPTURE.divc --out RUN.csv [--mode floor|passband|nnr] [--combine]\n"
          "       [--acquire SECONDS]... [--tau S] [--cohmin C] [--guard HZ] [--half HZ]\n"
          "       [--hold FROM TO]... [--premium] [--no-cw-band]\n", p);
  exit(2);
}

int main(int argc, char **argv) {
  const char *cap = NULL, *outp = NULL;
  int mode = ANULL_MODE_FLOOR, combine = 0, nacq = 0;
  double acq[MAX_ACQ], tau = 0, cohmin = 0, guard = -1, half = -1;
  double hold_from[MAX_ACQ], hold_to[MAX_ACQ];
  int nhold = 0, premium = 0, cw_band = 1;

  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--out") && i + 1 < argc) { outp = argv[++i]; }
    else if (!strcmp(argv[i], "--combine")) { combine = 1; }
    else if (!strcmp(argv[i], "--tau") && i + 1 < argc) { tau = atof(argv[++i]); }
    else if (!strcmp(argv[i], "--cohmin") && i + 1 < argc) { cohmin = atof(argv[++i]); }
    else if (!strcmp(argv[i], "--guard") && i + 1 < argc) { guard = atof(argv[++i]); }
    else if (!strcmp(argv[i], "--half") && i + 1 < argc) { half = atof(argv[++i]); }
    else if (!strcmp(argv[i], "--premium")) { premium = 1; }
    else if (!strcmp(argv[i], "--no-cw-band")) { cw_band = 0; }
    else if (!strcmp(argv[i], "--hold") && i + 2 < argc && nhold < MAX_ACQ) {
      hold_from[nhold] = atof(argv[++i]);
      hold_to[nhold++] = atof(argv[++i]);
    }
    else if (!strcmp(argv[i], "--acquire") && i + 1 < argc && nacq < MAX_ACQ) { acq[nacq++] = atof(argv[++i]); }
    else if (!strcmp(argv[i], "--mode") && i + 1 < argc) {
      const char *m = argv[++i];

      if (!strcmp(m, "floor")) { mode = ANULL_MODE_FLOOR; }
      else if (!strcmp(m, "passband")) { mode = ANULL_MODE_PASSBAND; }
      else if (!strcmp(m, "nnr")) { mode = ANULL_MODE_PB_NNR; }
      else { usage(argv[0]); }
    } else if (argv[i][0] != '-' && cap == NULL) { cap = argv[i]; }
    else { usage(argv[0]); }
  }

  if (cap == NULL || outp == NULL) { usage(argv[0]); }

  FILE *f = fopen(cap, "rb");
  struct divcap_header h;

  if (f == NULL) { perror(cap); return 1; }

  if (fread(&h, sizeof(h), 1, f) != 1 || memcmp(h.magic, DIVCAP_MAGIC, 8) != 0
      || h.version < DIVCAP_VERSION_MIN || h.version > DIVCAP_VERSION) {
    fprintf(stderr, "%s: not a capture this tool reads\n", cap);
    return 1;
  }

  const int n = (int)h.nfft, rate = (int)h.sample_rate;
  float *a0 = malloc(8 * n), *a1 = malloc(8 * n);
  double *d0 = malloc(16 * n), *d1 = malloc(16 * n);
  double *in[2] = { d0, d1 };
  FILE *out = fopen(outp, "w");

  if (out == NULL) { perror(outp); return 1; }

  create_anullEXT(0, 0, 2, 0, rate);

  if (tau > 0) { SetEXTANULLTau(0, tau); }

  if (cohmin > 0) { SetEXTANULLThreshold(0, cohmin); }

  if (guard >= 0 || half > 0) { SetEXTANULLEstBand(0, guard >= 0 ? guard : 1500.0, half > 0 ? half : 60000.0); }

  SetEXTANULLCombine(0, combine);
  GetEXTANULLInfo(0, info);
  const int tn = (int)info[ANULL_INFO_NFFT];
  fprintf(out, "block,t,locked,confirming,quality,snr,freq_off,ok,wr,wi,arm_valid,arm_db,arm_pick,tone,norm,"
          "state,coherence,depth,applied,pbchange,delay_us,sync,dropped,restarts,w0r,w0i,"
          "s_looks,s_group,s_needed,s_group_coh,s_best_bin,s_coherent,s_free,s_pb_bins\n");
  struct divcap_block m;
  long nb = 0;
  int pending = 0, started = 0, next_acq = 0, gaps = 0, flushes = 0;
  double flo = NAN, fhi = NAN, fo = NAN;
  int64_t freq = 0;
  int32_t att0 = 0, att1 = 0, rmode = -1;
  int holding = 0;

  while (fread(&m, sizeof(m), 1, f) == 1 && m.rec_magic == DIVCAP_REC_MAGIC) {
    if (fread(a0, 8, n, f) != (size_t)n || fread(a1, 8, n, f) != (size_t)n) { break; }

    const double t = (double)nb * n / rate;
    double bfo = (double)m.offset;

    if (m.mode == MODE_CWU) { bfo -= m.sidetone; }
    else if (m.mode == MODE_CWL) { bfo += m.sidetone; }

    if (!started) {
      SetEXTANULLNNRModel(0, ((m.mode == MODE_CWL || m.mode == MODE_CWU) ? 2 : 0) + premium);
      SetEXTANULLMode(0, mode);
    } else {
      if (m.att0 != att0 || m.att1 != att1 || llabs(m.frequency - freq) >= 100000) {
        flush_anullEXT(0);
        pending = 0;   // a flush restarts the estimator's fill at the next feed
        flushes++;
      }

      if (m.mode != rmode && ((m.mode == MODE_CWL || m.mode == MODE_CWU) != (rmode == MODE_CWL || rmode == MODE_CWU))) {
        SetEXTANULLNNRModel(0, ((m.mode == MODE_CWL || m.mode == MODE_CWU) ? 2 : 0) + premium);
        SetEXTANULLMode(0, mode);
      }
    }

    if (m.filter_low != flo || m.filter_high != fhi || bfo != fo) {
      flo = m.filter_low;
      fhi = m.filter_high;
      fo = bfo;

      if (mode != ANULL_MODE_FLOOR && cw_band && (m.mode == MODE_CWL || m.mode == MODE_CWU)) {
        // Guide 8.7.4: the passband modes get NNR's CW band, 200-3000 Hz on the sideband
        if (m.mode == MODE_CWL) { SetEXTANULLPassband(0, -3000.0 + fo, -200.0 + fo); }
        else { SetEXTANULLPassband(0, 200.0 + fo, 3000.0 + fo); }
      } else {
        SetEXTANULLPassband(0, flo + fo, fhi + fo);
      }

      SetEXTANULLShift(0, fo);
    }

    freq = m.frequency;
    att0 = m.att0;
    att1 = m.att1;
    rmode = m.mode;

    if (!started) {
      SetEXTANULLRun(0, 1);
      started = 1;
    }

    if (m.dropped) { gaps++; }

    int hold = 0;

    for (int h = 0; h < nhold; h++) { hold |= (t >= hold_from[h] && t < hold_to[h]); }

    if (hold != holding) {
      SetEXTANULLHold(0, hold);
      holding = hold;
    }

    while (next_acq < nacq && acq[next_acq] <= t) {
      SetEXTANULLAcquire(0);
      next_acq++;
    }

    for (int i = 0; i < 2 * n; i++) {
      d0[i] = a0[i];
      d1[i] = a1[i];
    }

    for (int done = 0; done < n;) {
      int k = tn - pending;

      if (k > n - done) { k = n - done; }

      double *chunk[2] = { in[0] + 2 * done, in[1] + 2 * done };
      GetEXTANULLInfo(0, info);
      const double before = info[ANULL_INFO_FRAMES];
      xanullEXT(0, k, chunk);
      pending += k;
      done += k;

      if (pending == tn) {
        wait_frame(before);
        pending = 0;
      }
    }

    double Iw[2], Qw[2];
    GetEXTANULLWeights(0, Iw, Qw);
    GetEXTANULLInfo(0, info);
    const double den = Iw[0] * Iw[0] + Qw[0] * Qw[0];
    double wr = 0, wi = 0;

    if (den > 0) {   // W1 / W0
      wr = (Iw[1] * Iw[0] + Qw[1] * Qw[0]) / den;
      wi = (Qw[1] * Iw[0] - Iw[1] * Qw[0]) / den;
    }

    const int st = (int)info[ANULL_INFO_STATE];
    fprintf(out, "%ld,%.4f,0,0,%.6g,%.4f,0,%d,%.9g,%.9g,0,0,0,,1,%d,%.6g,%.3f,%.3f,%.3f,%.4f,%.0f,%.0f,%.0f,%.9g,%.9g\n",
            nb, t, info[ANULL_INFO_COHERENCE], info[ANULL_INFO_PASSBAND],
            (wr != 0 || wi != 0) ? 1 : 0, wr, wi,
            st, info[ANULL_INFO_COHERENCE], info[ANULL_INFO_DEPTH], info[ANULL_INFO_APPLIED],
            info[ANULL_INFO_PASSBAND], 1e6 * info[ANULL_INFO_DELAY], info[ANULL_INFO_SYNC],
            info[ANULL_INFO_DROPPED], info[ANULL_INFO_RESTARTS], Iw[0], Qw[0]);
    {
      // The search figures (Guide 8.7.8): why an acquire or an NNR search does or does not
      // find its group. Appended after the run_ref-compatible columns.
      double srch[ANULL_SRCH_INFO_SIZE];
      GetEXTANULLSearchInfo(0, srch);
      fseek(out, -1, SEEK_CUR);
      for (int j = 0; j < ANULL_SRCH_INFO_SIZE; j++) { fprintf(out, ",%.6g", srch[j]); }
      fputc('\n', out);
    }
    nb++;
  }

  SetEXTANULLRun(0, 0);
  destroy_anullEXT(0);
  fclose(out);
  fclose(f);
  fprintf(stderr, "%s: %ld blocks, %d recorded gaps, %d flushes, %.0f frames, %.0f dropped, %.0f sync events\n",
          cap, nb, gaps, flushes, info[ANULL_INFO_FRAMES], info[ANULL_INFO_DROPPED], info[ANULL_INFO_SYNC]);
  return 0;
}
