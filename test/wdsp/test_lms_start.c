/*
 * ANF and ANR already on when a channel starts (LC-092), against the built
 * wdsp/libwdsp.a.
 *
 * With the Low Latency (minimum phase) bandpass WDSP 2.2.0's filters
 * diverge in the first blocks: a loud burst, and ANF then lets the tone it
 * should notch through for tens of seconds. Checked here with a 1 kHz tone
 * in noise, at a strong and at a very weak level (the weak one is what
 * 2.2.0's small floor in the same line is there for): no block of the run
 * louder than twice what it is with the filter off, and the last second
 * within 1 dB of the same run with the Linear Phase bandpass, where the
 * fault never was.
 *
 *   make -C test/wdsp run
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <fftw3.h>
#include "wdsp.h"

#define N    1024
#define RATE 48000
#define SECS 8

enum { OFF, ANR, ANF };

static double gauss(void) {
  const double u = (rand() + 1.0) / (RAND_MAX + 2.0), v = (rand() + 1.0) / (RAND_MAX + 2.0);
  return sqrt(-2.0 * log(u)) * cos(2.0 * M_PI * v);
}

/* output / input RMS over the last second; *peak is the loudest block */
static double run(int what, int mp, double tone, double *peak) {
  static double in[2 * N], out[2 * N];
  const int blocks = SECS * RATE / N, last = RATE / N;
  double ph = 0.0, pin = 0.0, pout = 0.0;
  int e;
  srand(1);
  *peak = 0.0;
  OpenChannel(0, N, N, RATE, RATE, RATE, 0, 0, 0.010, 0.025, 0.0, 0.010, 1);
  SetRXAMode(0, 1);
  SetRXAAGCMode(0, 0);
  SetRXAAGCFixed(0, 0.0);
  RXASetPassband(0, 150.0, 2850.0);
  RXASetNC(0, 2048);
  RXASetMP(0, mp);
  SetRXAANRRun(0, what == ANR);
  SetRXAANFRun(0, what == ANF);
  SetChannelState(0, 1, 0);

  for (int k = 0; k < blocks; k++) {
    double a = 0.0, b = 0.0;

    for (int i = 0; i < N; i++) {
      in[2 * i] = tone * (cos(ph) + 0.4 * gauss());
      in[2 * i + 1] = tone * (-sin(ph) + 0.4 * gauss());   /* WDSP takes I/Q this way round */
      ph = fmod(ph + 2.0 * M_PI * 1000.0 / RATE, 2.0 * M_PI);
      a += in[2 * i] * in[2 * i] + in[2 * i + 1] * in[2 * i + 1];
    }

    fexchange0(0, in, out, &e);

    for (int i = 0; i < 2 * N; i++) { b += out[i] * out[i]; }

    if (!(sqrt(b / a) <= *peak)) { *peak = sqrt(b / a); }

    if (k >= blocks - last) { pin += a; pout += b; }
  }

  CloseChannel(0);
  return sqrt(pout / pin);
}

int main(void) {
  static const char *name[] = { "off", "ANR", "ANF" };
  static const double level[] = { 0.05, 1e-6 };
  int fails = 0;
  fftw_set_timelimit(0.02);     /* no wisdom needed; only planning is affected */

  for (int l = 0; l < 2; l++) {
    double peak_off;
    const double off = run(OFF, 1, level[l], &peak_off);
    printf("tone %-6g filter off: %.2f\n", level[l], off);

    for (int w = ANR; w <= ANF; w++) {
      double pl, pm;
      const double lin = run(w, 0, level[l], &pl);
      const double min = run(w, 1, level[l], &pm);
      const double db = 20.0 * log10(min / lin);
      const int ok = pm < 2.0 * peak_off && pl < 2.0 * peak_off && fabs(db) < 1.0
                     && (w != ANF || lin < 0.5 * off);
      printf("  %s  last second: Linear Phase %.3f, Low Latency %.3f (%+.1f dB); loudest block %.2f, %.2f  %s\n",
             name[w], lin, min, db, pl, pm, ok ? "OK" : "FAIL");
      fails += !ok;
    }
  }

  printf("%s\n", fails ? "FAIL" : "PASS");
  return fails != 0;
}
