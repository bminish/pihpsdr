/*
 * An equaliser point at 0 Hz (LC-089), against the built wdsp/libwdsp.a.
 *
 * piHPSDR's default profiles leave the equaliser's second point at 0 Hz.
 * WDSP 2.2.0 then divides 0 by 0 and every output sample is NaN. Checked
 * for RX, for TX, and for TX with the values of the Contest and DX
 * profiles: every sample is finite, and a 1 kHz tone comes out as loud as
 * with that point at 1 Hz, where the fault never was.
 *
 *   make -C test/wdsp run
 */
#include <math.h>
#include <stdio.h>
#include <fftw3.h>
#include "wdsp.h"

#define N 512

static double level(int tx, int profile, double f2, long *bad) {
  double F[11] = { 0, 50, f2, 200, 500, 1000, 1500, 2000, 2500, 3000, 5000 };
  double flat[11] = { 0 }, dx[11] = { 0, 1, 0, 3, 5, 4, 3, 1, 0, -1, -1 };
  double *G = profile ? dx : flat;
  static double in[2 * N], out[2 * N];
  double ph = 0.0, p = 0.0;
  int e;
  OpenChannel(0, N, 2048, 48000, 48000, 48000, tx, 1, 0.010, 0.025, 0.0, 0.010, 1);

  if (tx) {
    SetTXAMode(0, 1);
    SetTXABandpassFreqs(0, 150.0, 2850.0);
    SetTXACompressorRun(0, profile);
    SetTXACompressorGain(0, 10.0);
    SetTXAEQProfile(0, 10, F, G);
    SetTXAEQRun(0, 1);
  } else {
    SetRXAMode(0, 1);
    SetRXAAGCMode(0, 0);
    SetRXAAGCFixed(0, 0.0);
    RXASetPassband(0, 150.0, 2850.0);
    SetRXAEQProfile(0, 10, F, G);
    SetRXAEQRun(0, 1);
  }

  *bad = 0;

  for (int k = 0; k < 150; k++) {
    for (int i = 0; i < N; i++) {
      in[2 * i] = 0.1 * cos(ph);
      in[2 * i + 1] = tx ? 0.0 : -0.1 * sin(ph);   /* WDSP takes I/Q this way round */
      ph = fmod(ph + 2.0 * M_PI * 1000.0 / 48000.0, 2.0 * M_PI);
    }

    fexchange0(0, in, out, &e);

    for (int i = 0; i < 2 * N; i++) {
      if (!isfinite(out[i])) { (*bad)++; } else if (k >= 100) { p += out[i] * out[i]; }
    }
  }

  CloseChannel(0);
  return 10.0 * log10(p / (50.0 * N) + 1e-30);
}

int main(void) {
  static const char *name[] = { "RX, flat", "TX, flat", "TX, Contest/DX" };
  int fails = 0;
  fftw_set_timelimit(0.02);     /* no wisdom needed; only planning is affected */

  for (int c = 0; c < 3; c++) {
    long bad0, bad1;
    const double ref = level(c > 0, c == 2, 1.0, &bad1);
    const double got = level(c > 0, c == 2, 0.0, &bad0);
    const int ok = bad0 == 0 && bad1 == 0 && fabs(got - ref) < 0.1 && ref > -60.0;
    printf("%-15s point at 1 Hz %7.2f dB, at 0 Hz %7.2f dB, %ld samples not finite  %s\n",
           name[c], ref, got, bad0, ok ? "OK" : "FAIL");
    fails += !ok;
  }

  printf("%s\n", fails ? "FAIL" : "PASS");
  return fails != 0;
}
