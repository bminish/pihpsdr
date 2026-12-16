/*
 * Smoke test for WDSP 2.20's Adaptive Null Estimator (wdsp/anull.c), which
 * upstream's tree did not build. It checks that the estimator links, runs
 * on its worker thread, and does what the WDSP Guide (sec. 8.7) says, on
 * synthetic two-antenna signals:
 *
 *   1. Sync check (Guide 8.7.7): both streams identical, as two DDCs on
 *      one ADC. Coherence 1, multiplier -1, delay 0, no sync events, at
 *      48, 96, 192 and 384 kHz.
 *   2. Floor mode: a local noise source heard by both antennas with a
 *      different complex gain, each antenna's own receiver noise 40 dB
 *      down, strong carriers outside the passband that reach the antennas
 *      in their own proportions, and a wanted tone in the passband. The
 *      multiplier must be the one that cancels the local noise, and the
 *      null it gives must be within 1 dB of the best a scalar weight can
 *      do (the receivers' own noise sets that).
 *   3. No local noise: two independent noises. State "coherence below the
 *      threshold", and the reference stream passes alone (weights 1, 0).
 *   4. Every frame fed was processed: no dropped frames.
 *
 * Feeding is deterministic: one transform's worth of samples (info[13])
 * at a time, then wait for info[7] (frames processed) to count it. The
 * estimator drops a frame whose worker is still busy, so feeding a file
 * faster than that would lose frames at random. Offline replay tools
 * must feed the same way.
 *
 * This tests WDSP, not our engine. It is here so that a WDSP update that
 * breaks the estimator, or our build of it, is caught by "make run".
 */

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <unistd.h>
#include <complex.h>

#include "anull.h"
#include "wdsp_null_ids.h"

//
// src/wdsp_null_ids.h mirrors these for the GTK side, which cannot include
// anull.h (wdsp_platform.h's TRUE, FALSE, min and max clash with GLib). A
// WDSP update that renumbers one stops the build here.
//
_Static_assert(WN_INFO_SIZE == ANULL_INFO_SIZE, "WN_INFO_SIZE != ANULL_INFO_SIZE: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_STATE == ANULL_INFO_STATE, "WN_INFO_STATE != ANULL_INFO_STATE: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_COHERENCE == ANULL_INFO_COHERENCE, "WN_INFO_COHERENCE != ANULL_INFO_COHERENCE: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_DEPTH == ANULL_INFO_DEPTH, "WN_INFO_DEPTH != ANULL_INFO_DEPTH: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_APPLIED == ANULL_INFO_APPLIED, "WN_INFO_APPLIED != ANULL_INFO_APPLIED: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_PASSBAND == ANULL_INFO_PASSBAND, "WN_INFO_PASSBAND != ANULL_INFO_PASSBAND: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_INLIERS == ANULL_INFO_INLIERS, "WN_INFO_INLIERS != ANULL_INFO_INLIERS: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_DELAY == ANULL_INFO_DELAY, "WN_INFO_DELAY != ANULL_INFO_DELAY: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_FRAMES == ANULL_INFO_FRAMES, "WN_INFO_FRAMES != ANULL_INFO_FRAMES: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_DROPPED == ANULL_INFO_DROPPED, "WN_INFO_DROPPED != ANULL_INFO_DROPPED: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_SYNC == ANULL_INFO_SYNC, "WN_INFO_SYNC != ANULL_INFO_SYNC: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_MAG == ANULL_INFO_MAG, "WN_INFO_MAG != ANULL_INFO_MAG: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_PHASE == ANULL_INFO_PHASE, "WN_INFO_PHASE != ANULL_INFO_PHASE: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_RESTARTS == ANULL_INFO_RESTARTS, "WN_INFO_RESTARTS != ANULL_INFO_RESTARTS: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_NFFT == ANULL_INFO_NFFT, "WN_INFO_NFFT != ANULL_INFO_NFFT: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_BINWIDTH == ANULL_INFO_BINWIDTH, "WN_INFO_BINWIDTH != ANULL_INFO_BINWIDTH: update src/wdsp_null_ids.h");
_Static_assert(WN_INFO_LASTSTEP == ANULL_INFO_LASTSTEP, "WN_INFO_LASTSTEP != ANULL_INFO_LASTSTEP: update src/wdsp_null_ids.h");
_Static_assert(WN_STATE_OFF == ANULL_STATE_OFF, "WN_STATE_OFF != ANULL_STATE_OFF: update src/wdsp_null_ids.h");
_Static_assert(WN_STATE_ACQUIRING == ANULL_STATE_ACQUIRING, "WN_STATE_ACQUIRING != ANULL_STATE_ACQUIRING: update src/wdsp_null_ids.h");
_Static_assert(WN_STATE_NULLING == ANULL_STATE_NULLING, "WN_STATE_NULLING != ANULL_STATE_NULLING: update src/wdsp_null_ids.h");
_Static_assert(WN_STATE_LOWCOH == ANULL_STATE_LOWCOH, "WN_STATE_LOWCOH != ANULL_STATE_LOWCOH: update src/wdsp_null_ids.h");
_Static_assert(WN_STATE_HELD == ANULL_STATE_HELD, "WN_STATE_HELD != ANULL_STATE_HELD: update src/wdsp_null_ids.h");
_Static_assert(WN_STATE_UNACQUIRED == ANULL_STATE_UNACQUIRED, "WN_STATE_UNACQUIRED != ANULL_STATE_UNACQUIRED: update src/wdsp_null_ids.h");
_Static_assert(WN_STATE_OBSCURED == ANULL_STATE_OBSCURED, "WN_STATE_OBSCURED != ANULL_STATE_OBSCURED: update src/wdsp_null_ids.h");
_Static_assert(WN_MODE_FLOOR == ANULL_MODE_FLOOR, "WN_MODE_FLOOR != ANULL_MODE_FLOOR: update src/wdsp_null_ids.h");
_Static_assert(WN_MODE_PASSBAND == ANULL_MODE_PASSBAND, "WN_MODE_PASSBAND != ANULL_MODE_PASSBAND: update src/wdsp_null_ids.h");
_Static_assert(WN_MODE_PB_NNR == ANULL_MODE_PB_NNR, "WN_MODE_PB_NNR != ANULL_MODE_PB_NNR: update src/wdsp_null_ids.h");
_Static_assert(WN_CMB_INFO_SIZE == ANULL_CMB_INFO_SIZE, "WN_CMB_INFO_SIZE != ANULL_CMB_INFO_SIZE: update src/wdsp_null_ids.h");
_Static_assert(WN_CMB_STATE == ANULL_CMB_STATE, "WN_CMB_STATE != ANULL_CMB_STATE: update src/wdsp_null_ids.h");
_Static_assert(WN_CMB_SNR_REF == ANULL_CMB_SNR_REF, "WN_CMB_SNR_REF != ANULL_CMB_SNR_REF: update src/wdsp_null_ids.h");
_Static_assert(WN_CMB_SNR_AUX == ANULL_CMB_SNR_AUX, "WN_CMB_SNR_AUX != ANULL_CMB_SNR_AUX: update src/wdsp_null_ids.h");
_Static_assert(WN_CMB_SNR_BASE == ANULL_CMB_SNR_BASE, "WN_CMB_SNR_BASE != ANULL_CMB_SNR_BASE: update src/wdsp_null_ids.h");
_Static_assert(WN_CMB_SNR_CMB == ANULL_CMB_SNR_CMB, "WN_CMB_SNR_CMB != ANULL_CMB_SNR_CMB: update src/wdsp_null_ids.h");
_Static_assert(WN_CMB_GAIN == ANULL_CMB_GAIN, "WN_CMB_GAIN != ANULL_CMB_GAIN: update src/wdsp_null_ids.h");
_Static_assert(WN_CMB_BINS == ANULL_CMB_BINS, "WN_CMB_BINS != ANULL_CMB_BINS: update src/wdsp_null_ids.h");
_Static_assert(WN_CMB_OFF == ANULL_CMB_OFF, "WN_CMB_OFF != ANULL_CMB_OFF: update src/wdsp_null_ids.h");
_Static_assert(WN_CMB_WAITING == ANULL_CMB_WAITING, "WN_CMB_WAITING != ANULL_CMB_WAITING: update src/wdsp_null_ids.h");
_Static_assert(WN_CMB_BASE == ANULL_CMB_BASE, "WN_CMB_BASE != ANULL_CMB_BASE: update src/wdsp_null_ids.h");
_Static_assert(WN_CMB_COMBINING == ANULL_CMB_COMBINING, "WN_CMB_COMBINING != ANULL_CMB_COMBINING: update src/wdsp_null_ids.h");
_Static_assert(WN_SRCH_INFO_SIZE == ANULL_SRCH_INFO_SIZE, "WN_SRCH_INFO_SIZE != ANULL_SRCH_INFO_SIZE: update src/wdsp_null_ids.h");
_Static_assert(WN_SRCH_LOOKS == ANULL_SRCH_LOOKS, "WN_SRCH_LOOKS != ANULL_SRCH_LOOKS: update src/wdsp_null_ids.h");
_Static_assert(WN_SRCH_GROUP == ANULL_SRCH_GROUP, "WN_SRCH_GROUP != ANULL_SRCH_GROUP: update src/wdsp_null_ids.h");
_Static_assert(WN_SRCH_NEEDED == ANULL_SRCH_NEEDED, "WN_SRCH_NEEDED != ANULL_SRCH_NEEDED: update src/wdsp_null_ids.h");
_Static_assert(WN_SRCH_GROUP_COH == ANULL_SRCH_GROUP_COH, "WN_SRCH_GROUP_COH != ANULL_SRCH_GROUP_COH: update src/wdsp_null_ids.h");
_Static_assert(WN_SRCH_BEST_BIN == ANULL_SRCH_BEST_BIN, "WN_SRCH_BEST_BIN != ANULL_SRCH_BEST_BIN: update src/wdsp_null_ids.h");
_Static_assert(WN_SRCH_COHERENT == ANULL_SRCH_COHERENT, "WN_SRCH_COHERENT != ANULL_SRCH_COHERENT: update src/wdsp_null_ids.h");
_Static_assert(WN_SRCH_FREE == ANULL_SRCH_FREE, "WN_SRCH_FREE != ANULL_SRCH_FREE: update src/wdsp_null_ids.h");
_Static_assert(WN_SRCH_PB_BINS == ANULL_SRCH_PB_BINS, "WN_SRCH_PB_BINS != ANULL_SRCH_PB_BINS: update src/wdsp_null_ids.h");

static int failures = 0;

static void check(int ok, const char *fmt, double a, double b) {
  char what[256];
  snprintf(what, sizeof what, fmt, a, b);
  printf("  %s: %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) failures++;
}

//
// xorshift64* and Box-Muller: a fixed seed, so every run is the same run.
//
static unsigned long long rng_state = 0x9E3779B97F4A7C15ULL;

static double urand(void) {
  rng_state ^= rng_state >> 12;
  rng_state ^= rng_state << 25;
  rng_state ^= rng_state >> 27;
  return ((rng_state * 0x2545F4914F6CDD1DULL) >> 11) * (1.0 / 9007199254740992.0);
}

// complex Gaussian, unit power
static double complex cgauss(void) {
  double u = urand(), v = urand();
  if (u < 1e-300) u = 1e-300;
  const double r = sqrt(-log(u));
  return r * cos(2.0 * M_PI * v) + I * r * sin(2.0 * M_PI * v);
}

#define NCARRIERS 6

typedef struct {
  int rate;
  int local;                  // 1: a local noise source heard by both antennas
  double complex g;           // the local noise at arm 1, relative to arm 0
  double rx_noise;            // each receiver's own noise, amplitude
  int carriers;               // strong carriers outside the passband
  double complex cg[NCARRIERS];
  double cf[NCARRIERS];
  double tone_hz;             // wanted tone in the passband, arm 0 and arm 1
  long n;                     // sample counter, for the phases
} SCENE;

//
// One block of both streams, interleaved I/Q as WDSP takes them. With
// n0 != NULL, the parts that the null acts on are returned separately
// (arm 0's and arm 1's local noise + receiver noise), for the depth check.
//
static void make_block(SCENE *s, int ns, double *z0, double *z1, double complex *n0, double complex *n1) {
  for (int j = 0; j < ns; j++, s->n++) {
    const double t = (double)s->n / s->rate;
    double complex a0 = 0, a1 = 0;
    const double complex loc = s->local ? cgauss() : 0;
    const double complex r0 = s->rx_noise * cgauss();
    const double complex r1 = s->rx_noise * cgauss();

    if (s->local) {
      a0 += loc;
      a1 += s->g * loc;
    }

    if (!s->local) {
      // no local source: each antenna hears its own, independent noise
      a0 += cgauss();
      a1 += cgauss();
    }

    a0 += r0;
    a1 += r1;

    if (n0) {
      n0[j] = a0;
      n1[j] = a1;
    }

    for (int k = 0; k < s->carriers; k++) {
      const double complex c = 3.0 * cexp(I * 2.0 * M_PI * s->cf[k] * t);
      a0 += c;
      a1 += s->cg[k] * c;
    }

    if (s->tone_hz != 0.0) {
      const double complex c = 0.5 * cexp(I * 2.0 * M_PI * s->tone_hz * t);
      a0 += c;
      a1 += 0.3 * cexp(I * 1.1) * c;
    }

    z0[2 * j] = creal(a0);
    z0[2 * j + 1] = cimag(a0);
    z1[2 * j] = creal(a1);
    z1[2 * j + 1] = cimag(a1);
  }
}

//
// Feed nframes transforms, each one only once the worker has processed the
// one before. Returns 0 if the worker stalls.
//
static int feed(SCENE *s, int nframes) {
  double info[ANULL_INFO_SIZE];
  GetEXTANULLInfo(0, info);
  const int nfft = (int)info[ANULL_INFO_NFFT];
  double *z0 = malloc(2 * nfft * sizeof(double));
  double *z1 = malloc(2 * nfft * sizeof(double));
  double *in[2] = { z0, z1 };
  int ok = 1;

  for (int f = 0; f < nframes && ok; f++) {
    const double before = info[ANULL_INFO_FRAMES];
    make_block(s, nfft, z0, z1, NULL, NULL);
    xanullEXT(0, nfft, in);

    for (int waited = 0;; waited++) {
      GetEXTANULLInfo(0, info);

      if (info[ANULL_INFO_FRAMES] > before) {
        break;
      }

      if (waited > 20000) {   // 2 s at 100 us
        ok = 0;
        break;
      }

      usleep(100);
    }
  }

  free(z0);
  free(z1);
  return ok;
}

static void start(int rate) {
  create_anullEXT(0, 0, 2, 0, rate);
  SetEXTANULLPassband(0, 150.0, 2850.0);   // USB, no shift
  SetEXTANULLShift(0, 0.0);
  SetEXTANULLMode(0, ANULL_MODE_FLOOR);
  SetEXTANULLRun(0, 1);
}

static void stop(void) {
  SetEXTANULLRun(0, 0);
  destroy_anullEXT(0);
}

static double wrap(double p) {
  while (p > M_PI) p -= 2.0 * M_PI;
  while (p < -M_PI) p += 2.0 * M_PI;
  return p;
}

static void check_sync(int rate) {
  SCENE s = { .rate = rate, .local = 1, .g = 1.0, .rx_noise = 0.0 };
  double info[ANULL_INFO_SIZE], Iw[2], Qw[2];
  printf("sync check, %d Hz: both streams identical\n", rate);
  start(rate);
  const int fed = feed(&s, 60);
  check(fed, "%.0f frames fed, the worker kept up%.0s", 60, 0);
  GetEXTANULLInfo(0, info);
  GetEXTANULLWeights(0, Iw, Qw);
  const double mag = hypot(Iw[1], Qw[1]);
  const double ph = atan2(Qw[1], Iw[1]);
  check(info[ANULL_INFO_STATE] == ANULL_STATE_NULLING, "state %.0f, want %.0f (nulling)", info[ANULL_INFO_STATE],
        ANULL_STATE_NULLING);
  check(info[ANULL_INFO_COHERENCE] > 0.999, "coherence %.4f, want 1.000%.0s", info[ANULL_INFO_COHERENCE], 0);
  check(fabs(mag - 1.0) < 1e-3 && fabs(wrap(ph - M_PI)) < 1e-3, "multiplier %.4f at %.2f deg, want 1 at 180", mag,
        ph * 180.0 / M_PI);
  check(fabs(info[ANULL_INFO_DELAY]) < 1e-9, "delay %.3g, want 0%.0s", info[ANULL_INFO_DELAY], 0);
  check(info[ANULL_INFO_SYNC] == 0 && info[ANULL_INFO_DROPPED] == 0, "sync events %.0f, dropped frames %.0f, want 0, 0",
        info[ANULL_INFO_SYNC], info[ANULL_INFO_DROPPED]);
  stop();
}

static void check_floor(int rate) {
  SCENE s = { .rate = rate, .local = 1, .g = 0.5 * cexp(I * 0.7), .rx_noise = 0.01, .carriers = NCARRIERS,
              .tone_hz = 1000.0 };
  // carriers well outside the passband and its guard, both sides, each
  // reaching arm 1 in its own proportion (another direction)
  const double cf[NCARRIERS] = { -15000, -9000, -6200, 6100, 11000, 17000 };

  for (int k = 0; k < NCARRIERS; k++) {
    s.cf[k] = cf[k] * rate / 48000.0;
    s.cg[k] = (0.3 + 0.25 * k) * cexp(I * (2.1 - 0.9 * k));
  }

  double info[ANULL_INFO_SIZE], Iw[2], Qw[2];
  printf("floor mode, %d Hz: local noise, 40 dB down receiver noise, %d carriers, a wanted tone\n", rate, NCARRIERS);
  start(rate);
  const int fed = feed(&s, 100);
  check(fed, "%.0f frames fed, the worker kept up%.0s", 100, 0);
  GetEXTANULLInfo(0, info);
  GetEXTANULLWeights(0, Iw, Qw);
  const double complex w = Iw[1] + I * Qw[1];
  const double complex want = -1.0 / s.g;
  check(info[ANULL_INFO_STATE] == ANULL_STATE_NULLING, "state %.0f, want %.0f (nulling)", info[ANULL_INFO_STATE],
        ANULL_STATE_NULLING);
  check(Iw[0] == 1.0 && Qw[0] == 0.0, "reference weight %.3f%+.3fi, want 1 (combining is off)", Iw[0], Qw[0]);
  check(cabs(w - want) / cabs(want) < 0.02, "multiplier off the cancelling one by %.2f %% (limit 2 %%)%.0s",
        100.0 * cabs(w - want) / cabs(want), 0);
  //
  // The null on fresh data: local noise + receiver noise, carriers and tone
  // left out, through the estimator's weight and through the ideal one.
  //
  const int ns = 1 << 16;
  double *z0 = malloc(2 * ns * sizeof(double)), *z1 = malloc(2 * ns * sizeof(double));
  double complex *n0 = malloc(ns * sizeof(double complex)), *n1 = malloc(ns * sizeof(double complex));
  make_block(&s, ns, z0, z1, n0, n1);
  double p_in = 0, p_got = 0, p_best = 0;

  for (int j = 0; j < ns; j++) {
    p_in += pow(cabs(n0[j]), 2);
    p_got += pow(cabs(n0[j] + w * n1[j]), 2);
    p_best += pow(cabs(n0[j] + want * n1[j]), 2);
  }

  const double got = 10.0 * log10(p_got / p_in), best = 10.0 * log10(p_best / p_in);
  check(got < best + 1.0, "null %.1f dB, the ideal weight %.1f dB (within 1 dB)", got, best);
  printf("  info: coherence %.4f, depth %.1f, applied %.1f, passband %.1f, delay %.3g\n",
         info[ANULL_INFO_COHERENCE], info[ANULL_INFO_DEPTH], info[ANULL_INFO_APPLIED], info[ANULL_INFO_PASSBAND],
         info[ANULL_INFO_DELAY]);
  free(z0);
  free(z1);
  free(n0);
  free(n1);
  stop();
}

static void check_no_local(int rate) {
  SCENE s = { .rate = rate, .local = 0, .rx_noise = 0.0 };
  double info[ANULL_INFO_SIZE], Iw[2], Qw[2];
  printf("no local noise, %d Hz: two independent noises\n", rate);
  start(rate);
  const int fed = feed(&s, 100);
  check(fed, "%.0f frames fed, the worker kept up%.0s", 100, 0);
  GetEXTANULLInfo(0, info);
  GetEXTANULLWeights(0, Iw, Qw);
  check(info[ANULL_INFO_STATE] == ANULL_STATE_LOWCOH, "state %.0f, want %.0f (coherence below the threshold)",
        info[ANULL_INFO_STATE], ANULL_STATE_LOWCOH);
  check(Iw[0] == 1.0 && Qw[0] == 0.0 && Iw[1] == 0.0 && Qw[1] == 0.0,
        "weights %.3f, %.3f (magnitudes), want 1, 0: the reference passes alone", hypot(Iw[0], Qw[0]),
        hypot(Iw[1], Qw[1]));
  stop();
}

int main(void) {
  const int rates[] = { 48000, 96000, 192000, 384000 };

  for (unsigned i = 0; i < sizeof rates / sizeof rates[0]; i++) {
    check_sync(rates[i]);
  }

  check_floor(48000);
  check_floor(192000);
  check_no_local(48000);
  check_no_local(192000);
  printf("%s\n", failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
