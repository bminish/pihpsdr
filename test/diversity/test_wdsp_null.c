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
#include "wdsp_null.h"
#include "wdsp_null_ids.h"

// ---- stubs for the piHPSDR globals wdsp_null.c touches ------------------
struct _vfo vfo[MAX_VFOS];
ADC adc[3];
RECEIVER *receiver[8];
int cw_keyer_sidetone_frequency = 700;
int radio_is_remote = 0;
static double set_gain = NAN, set_phase = NAN;
void radio_set_diversity_gain(double g) { set_gain = g; }
void radio_set_diversity_phase(double p) { set_phase = p; }
void t_print(const gchar *format, ...) { (void)format; }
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
  wdsp_null_set_enable(0);
  printf("%s\n", failures ? "FAIL" : "PASS");
  return failures ? 1 : 0;
}
