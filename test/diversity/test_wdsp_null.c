/*
 * src/wdsp_null.c, the console half of WDSP 2.20's Adaptive Null
 * Estimator, run for real against the radio's libwdsp.a, with only the
 * piHPSDR globals it reads stubbed (the real struct types, as in
 * test_modes_live). What is checked is our side: that the samples reach
 * the estimator, that the passband and shift it is given come from the
 * receiver, that the mix applies its multipliers, and the operator's
 * actions.
 *
 *   1. Floor mode through wdsp_null_mix(): a local noise heard by both
 *      antennas in different proportions, each receiver's own noise 40 dB
 *      down, a USB receiver. The mixed output must reach the null the
 *      ideal weight gives (within 1 dB), on samples the mix produced.
 *   2. The passband handed over is where the receiver listens, in USB and in
 *      CWU with a sidetone and a VFO offset (the shift not zero): a strong
 *      station heard by arm 0 alone fills the true passband, in stream
 *      bins -(edge + shift). The estimator's own passband reading,
 *      info[4], then stays near 0 dB (the station isn't nulled); were the
 *      passband handed over wrongly it would read the null, ~-33 dB. The
 *      control puts the station at the mirrored frequency instead, and
 *      must read deep, so the check is shown to tell the two apart.
 *   3. Copy to manual: the manual gain and phase become W1 / W0.
 *   4. A band change flushes (the restart counter moves), a change of
 *      filter alone does not.
 *   5. Switching off and on restarts the mix from arm 0 alone: the first
 *      sample after re-enabling is arm 0's.
 *   6. The live record (built with DIVERSITY_CAPTURE, as DIVCAP=1 builds
 *      are): with a capture "recording", wdsp_null_rec_poll() opens
 *      wdsp-null-<stamp>.csv beside it; one row per hand-over, every row
 *      the header's width, batches consecutive, each batch's start weight
 *      the target of two rows back, the operator's Acquire and the start and
 *      stop as event rows, nothing lost, and out_db showing the null that
 *      the mix applied.
 *
 * Paced: after each block the test waits until the worker has counted
 * every whole transform fed so far (as anull_ref does). No GLib main loop
 * runs, so the NNR model hand-off (g_idle_add) never fires; floor mode
 * does not use it.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <complex.h>
#include <unistd.h>
#include <gtk/gtk.h>

#include "mode.h"
#include "receiver.h"
#include "vfo.h"
#include "adc.h"
#include "radio.h"
#include "wdsp_null.h"
#include "wdsp_null_ids.h"

// ---- stubs for the piHPSDR globals wdsp_null.c touches ------------------
struct _vfo vfo[MAX_VFOS];
ADC adc[3];
RECEIVER *receiver[8];
int cw_keyer_sidetone_frequency = 700;
int radio_is_remote = 0;
int diversity_enabled = 0;
int div_auto_mode = DIV_MANUAL;
static double set_gain = NAN, set_phase = NAN;
void radio_set_diversity_gain(double g) { set_gain = g; }
void radio_set_diversity_phase(double p) { set_phase = p; }
void t_print(const gchar *format, ...) { (void)format; }
void t_perror(const char *string) { perror(string); }
volatile int div_capture_active = 0;
static char cap_path[512] = "";
const char *diversity_capture_path(void) { return cap_path; }
char *getProperty(const char *name) { (void)name; return NULL; }
void setProperty(const char *name, const char *value) { (void)name; (void)value; }
double myatof(const char *s) { return atof(s); }
// -------------------------------------------------------------------------

static int failures = 0;

static void check(int ok, const char *what) {
  printf("  %s: %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) { failures++; }
}

static unsigned long long rng = 0x9E3779B97F4A7C15ULL;

static double urand(void) {
  rng ^= rng >> 12;
  rng ^= rng << 25;
  rng ^= rng >> 27;
  return ((rng * 0x2545F4914F6CDD1DULL) >> 11) * (1.0 / 9007199254740992.0);
}

static double complex cgauss(void) {
  double u = urand(), v = urand();
  if (u < 1e-300) { u = 1e-300; }
  const double r = sqrt(-log(u));
  return r * cexp(I * 2.0 * M_PI * v);
}

static RECEIVER rx;
static const double complex G = 0.5 * 0.9004471023526769 + 0.5 * 0.4349655341112302 * I;   // 0.5 at 25.8 deg

static double info[WN_INFO_SIZE];

//
// Pacing: wait until the worker has counted every whole transform fed so
// far. A flush restarts the estimator's fill, so the count is re-based
// (fed = 0, base = frames) whenever the test causes one. A short timeout,
// not a failure: frames dropped are reported in info[8] and checked.
//
static long fed = 0;
static double base = 0;

static void pace(void) {
  wdsp_null_info(info);
  const double want = base + (double)(fed / (long)info[WN_INFO_NFFT]);

  for (int i = 0; i < 2500 && info[WN_INFO_FRAMES] < want; i++) {
    usleep(20);
    wdsp_null_info(info);
  }
}

static void rebase(void) {
  wdsp_null_info(info);
  fed = 0;
  base = info[WN_INFO_FRAMES];
}

//
// Feed nblk blocks of 1024 through the mix. Returns the output's power
// over the last `score` blocks, as a ratio to the local noise power at
// arm 0, with the residual measured on the noise parts alone.
//
//
// A station heard by arm 0 alone: 24 tones spread across [st_lo, st_hi]
// Hz of the stream, total power st_pow. st_pow = 0: none.
//
static double st_lo = 0, st_hi = 0, st_pow = 0;
static long n_t = 0;

static double complex station(void) {
  if (st_pow <= 0) { return 0; }

  double complex z = 0;
  const double t = (double)n_t / 48000.0;

  for (int k = 0; k < 24; k++) {
    const double f = st_lo + (st_hi - st_lo) * (k + 0.5) / 24.0;
    z += sqrt(st_pow / 24.0) * cexp(I * (2.0 * M_PI * f * t + 1.7 * k * k));
  }

  return z;
}

static double run(int nblk, int score) {
  double p_in = 0, p_out = 0;

  for (int b = 0; b < nblk; b++) {
    for (int j = 0; j < 1024; j++) {
      const double complex loc = cgauss();
      const double complex z0 = loc + 0.01 * cgauss() + station();
      n_t++;
      const double complex z1 = G * loc + 0.01 * cgauss();
      double io, qo;
      wdsp_null_mix(&rx, creal(z0), cimag(z0), creal(z1), cimag(z1), &io, &qo);

      if (b >= nblk - score) {
        p_in += pow(cabs(z0), 2);
        p_out += io * io + qo * qo;
      }
    }

    fed += 1024;
    pace();
  }

  return p_out / p_in;
}

int main(void) {
  memset(vfo, 0, sizeof(vfo));
  memset(&rx, 0, sizeof(rx));
  rx.id = 0;
  rx.sample_rate = 48000;
  rx.filter_low = 150;
  rx.filter_high = 2850;
  receiver[0] = &rx;
  vfo[0].mode = modeUSB;
  vfo[0].band = 5;
  //
  // Ideal: the residual with W1 = -1/G is the two receivers' own noise,
  // 0.01^2 (1 + 1/|G|^2) of the local noise power.
  //
  const double ideal = 10.0 * log10(1e-4 * (1.0 + 1.0 / pow(cabs(G), 2)));
  char what[200];
  printf("1. floor mode through the mix, USB 150-2850 Hz, no offset\n");
  wdsp_null_set_enable(1);
  check(wdsp_null_exists(), "the estimator was created on enable");
  rebase();
  double got = 10.0 * log10(run(150, 50));
  snprintf(what, sizeof what, "mixed output %.1f dB, ideal weight %.1f dB (within 1 dB)", got, ideal);
  check(got < ideal + 1.0, what);
  wdsp_null_info(info);
  snprintf(what, sizeof what, "state %.0f (nulling), coherence %.4f, %.0f dropped", info[WN_INFO_STATE],
           info[WN_INFO_COHERENCE], info[WN_INFO_DROPPED]);
  check(info[WN_INFO_STATE] == WN_STATE_NULLING && info[WN_INFO_DROPPED] == 0, what);
  printf("2. CWU, sidetone 700 Hz, VFO offset +2500 Hz: the shift is not zero\n");
  vfo[0].mode = modeCWU;
  vfo[0].offset = 2500;
  rx.filter_low = 450;    // rx_set_filter() folds the sidetone in: 700 +/- 250
  rx.filter_high = 950;
  got = 10.0 * log10(run(150, 50));
  snprintf(what, sizeof what, "mixed output %.1f dB, ideal weight %.1f dB (within 1 dB)", got, ideal);
  check(got < ideal + 1.0, what);
  printf("2b. the passband handed over is the receiver's\n");
  struct { const char *name; int mode; long long off; int lo, hi; double s_lo, s_hi; int right; } pc[] = {
    // USB 150-2850, no shift: passband bins -2850..-150 Hz
    { "USB, station in the passband",           modeUSB, 0,    150, 2850, -2850, -150, 1 },
    { "USB, station mirrored (control)",        modeUSB, 0,    150, 2850,   150, 2850, 0 },
    // CWU, sidetone 700, offset +2500: shift 1800, filter 450-950 -> bins -2750..-2250
    { "CWU +2500 Hz offset, station in the passband", modeCWU, 2500, 450, 950, -2750, -2250, 1 },
    { "CWU +2500 Hz offset, station mirrored (control)", modeCWU, 2500, 450, 950, 2250, 2750, 0 },
  };

  for (unsigned c = 0; c < sizeof pc / sizeof pc[0]; c++) {
    vfo[0].mode = pc[c].mode;
    vfo[0].offset = pc[c].off;
    rx.filter_low = pc[c].lo;
    rx.filter_high = pc[c].hi;
    st_lo = pc[c].s_lo;
    st_hi = pc[c].s_hi;
    st_pow = 0.5;   // ~17 dB over the local noise in a 2.7 kHz band
    run(100, 0);
    wdsp_null_info(info);
    const double pb = info[WN_INFO_PASSBAND];
    snprintf(what, sizeof what, "%s: passband reading %+.1f dB, want %s", pc[c].name, pb,
             pc[c].right ? "above -3 (the station kept)" : "below -20 (only the nulled noise there)");
    check(pc[c].right ? pb > -3.0 : pb < -20.0, what);
  }

  st_pow = 0;
  printf("3. Copy to manual\n");
  wdsp_null_copy_to_manual();
  const double complex want = -1.0 / G;
  snprintf(what, sizeof what, "manual gain %.2f dB, phase %.2f deg; want %.2f dB, %.2f deg", set_gain, set_phase,
           20.0 * log10(cabs(want)), carg(want) * 180.0 / M_PI);
  check(fabs(set_gain - 20.0 * log10(cabs(want))) < 0.1 && fabs(set_phase - carg(want) * 180.0 / M_PI) < 0.5, what);
  printf("4. flushes\n");
  wdsp_null_info(info);
  double r0 = info[WN_INFO_RESTARTS];
  rx.filter_low = 400;
  rx.filter_high = 1000;
  run(4, 0);
  wdsp_null_info(info);
  snprintf(what, sizeof what, "a filter change: restarts %.0f -> %.0f (no flush)", r0, info[WN_INFO_RESTARTS]);
  check(info[WN_INFO_RESTARTS] == r0, what);
  r0 = info[WN_INFO_RESTARTS];
  vfo[0].band = 6;
  run(1, 0);
  rebase();
  run(3, 0);
  wdsp_null_info(info);
  snprintf(what, sizeof what, "a band change: restarts %.0f -> %.0f (a flush)", r0, info[WN_INFO_RESTARTS]);
  check(info[WN_INFO_RESTARTS] > r0, what);
  printf("5. off and on again\n");
  wdsp_null_set_enable(0);
  wdsp_null_set_enable(1);
  double io, qo;
  wdsp_null_mix(&rx, 0.3, -0.2, 0.7, 0.9, &io, &qo);
  // W0 = 1, W1 = 0 at the start; the first sample's ramp step is from the
  // start towards the old target, which re-enabling has reset to zero
  snprintf(what, sizeof what, "first sample after re-enabling: %.4f%+.4fi, arm 0 is 0.3000-0.2000i", io, qo);
  check(fabs(io - 0.3) < 1e-12 && fabs(qo + 0.2) < 1e-12, what);
  printf("6. the live record beside a capture\n");
  {
    char dir[] = "/tmp/test_wdsp_null.XXXXXX";
    char csv[600];
    check(mkdtemp(dir) != NULL, "a scratch folder");
    snprintf(cap_path, sizeof cap_path, "%s/divcap-20261222-000000.divc", dir);
    snprintf(csv, sizeof csv, "%s/wdsp-null-20261222-000000.csv", dir);
    vfo[0].mode = modeUSB;
    vfo[0].offset = 0;
    rx.filter_low = 150;
    rx.filter_high = 2850;
    st_pow = 0;
    rebase();
    div_capture_active = 1;
    wdsp_null_rec_poll();
    const double got6 = 10.0 * log10(run(60, 10));
    wdsp_null_acquire();
    run(5, 0);
    div_capture_active = 0;
    wdsp_null_rec_poll();
    FILE *f = fopen(csv, "r");
    check(f != NULL, "wdsp-null-<stamp>.csv written beside the capture");
    int cols = 0, rows = 0, bad = 0, seq = 1, cont = 1, lost = 0, ev_start = 0, ev_acq = 0, ev_stop = 0;
    long last_batch = -1;
    double prev_w[4] = { 0 }, prev2_w[4] = { 0 }, last_p0 = 0, last_out = 0, last_state = -1;
    char line[4096];

    if (f != NULL && fgets(line, sizeof line, f)) {
      for (char *c = line; *c; c++) { cols += (*c == ','); }

      cols++;

      while (fgets(line, sizeof line, f)) {
        int n = 1;

        for (char *c = line; *c; c++) { n += (*c == ','); }

        if (n != cols) { bad++; }

        if (strstr(line, "\"start")) { ev_start++; }

        if (strstr(line, "\"acquire")) { ev_acq++; }

        if (strstr(line, "\"stop")) { ev_stop++; }

        if (line[strlen(line) - 2] == '"') { continue; }   // an event row

        double v[64];
        int k = 0;
        char *save = NULL;

        for (char *t = strtok_r(line, ",", &save); t && k < 64; t = strtok_r(NULL, ",", &save)) { v[k++] = atof(t); }

        // columns: 1 batch, 3 state, 19..22 w, 23..26 start, 30 p0_db, 32 out_db, 49 lost
        if (last_batch >= 0 && (long)v[1] != last_batch + 1) { seq = 0; }

        // The batch just mixed ramped from the target two hand-overs back to the last one.
        if (rows > 1) {
          for (int j = 0; j < 4; j++) { if (fabs(v[23 + j] - prev2_w[j]) > 1e-6 * (1 + fabs(prev2_w[j]))) { cont = 0; } }
        }

        for (int j = 0; j < 4; j++) { prev2_w[j] = prev_w[j]; prev_w[j] = v[19 + j]; }

        last_batch = (long)v[1];
        last_state = v[3];
        last_p0 = v[30];
        last_out = v[32];
        lost = (int)v[49];
        rows++;
      }

      fclose(f);
    }

    snprintf(what, sizeof what, "%d columns, %d data rows for 65 hand-overs, %d rows of another width", cols, rows, bad);
    check(cols == 51 && rows == 65 && bad == 0, what);
    check(seq, "batches consecutive");
    check(cont, "each batch started from the target two rows back (the ramp is continuous, one batch late)");
    snprintf(what, sizeof what, "events: start %d, acquire %d, stop %d; %d rows lost", ev_start, ev_acq, ev_stop, lost);
    check(ev_start == 1 && ev_acq == 1 && ev_stop == 1 && lost == 0, what);
    snprintf(what, sizeof what, "last row: state %.0f, out %.1f dB against arm 0 %.1f dB (the mix's %.1f dB null)",
             last_state, last_out, last_p0, got6);
    check(last_state == WN_STATE_NULLING && last_out < last_p0 - 25.0, what);
    unlink(csv);
    rmdir(dir);
  }
  wdsp_null_set_enable(0);
  //
  // devtest/everything: the Diversity menu's mode is the only switch.
  // WDSP Null runs exactly in mode WDSP with diversity on; every other
  // mode, diversity off, or a client leaves it off.
  //
  {
    printf("mode is the switch (wdsp_null_follow_mode)\n");
    static const struct { int en, mode, remote, want; const char *what; } c[] = {
      { 1, DIV_WDSP,      0, 1, "WDSP, diversity on: on" },
      { 1, DIV_AUTO_SUM,  0, 0, "Sum: off" },
      { 1, DIV_WDSP,      0, 1, "back to WDSP: on" },
      { 1, DIV_AUTO_NULL, 0, 0, "Null: off" },
      { 1, DIV_AUTO_BEST, 0, 0, "Best: off" },
      { 1, DIV_WDSP_FLOOR, 0, 0, "Floor (upstream's own): off" },
      { 1, DIV_WDSP_NNR,  0, 0, "NNR (upstream's own): off" },
      { 1, DIV_MANUAL,    0, 0, "Manual: off" },
      { 1, DIV_WDSP,      0, 1, "WDSP again: on" },
      { 0, DIV_WDSP,      0, 0, "diversity off in WDSP: off" },
      { 1, DIV_WDSP,      1, 0, "on a client: off" },
    };
    for (size_t k = 0; k < sizeof c / sizeof c[0]; k++) {
      diversity_enabled = c[k].en; div_auto_mode = c[k].mode; radio_is_remote = c[k].remote;
      wdsp_null_follow_mode();
      check(wdsp_null_enable == c[k].want, c[k].what);
    }
    radio_is_remote = 0;
    check(!div_mode_is_engine(DIV_WDSP) && !div_mode_is_engine(DIV_MANUAL) &&
          div_mode_is_engine(DIV_AUTO_SUM) && div_mode_is_engine(DIV_AUTO_NULL) &&
          div_mode_is_engine(DIV_AUTO_BEST), "our engine applies only in Sum, Null, Best");
  }
  printf("%s\n", failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
