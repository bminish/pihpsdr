/*
 * The RADE V2 correlator (src/rade_v2_correlator.c) against a known truth: a synthetic
 * cyclic-prefix signal on two arms, with a chosen phase and level between them and a chosen
 * carrier offset. The weight issued must add arm 1 in phase with arm 0 at every offset (LC-090:
 * one cross term had the offset doubled, not removed, and the weight turned 5.8 degrees per Hz).
 *
 *   make -C test/diversity test_rade_v2 && ./test/diversity/test_rade_v2
 */
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "rade_v2_correlator.h"

#define RATE   48000
#define UP     (RATE / 8000)
#define SECS   12
#define SETTLE 7                 // s; the lock takes about 5
#define BLK    4096
#define NC     14
#define SNR    2.0               // signal over noise in the modem's band, each arm, linear

static double uni(void) { return (rand() + 0.5) / (RAND_MAX + 1.0); }

static double complex gauss(void) {
  const double r = sqrt(-log(uni()));    // unit power, complex
  return r * cexp(I * 2.0 * M_PI * uni());
}

//
// One case. Returns 0 if the tracker never issued a weight.
//
static int run(int bank, double foff, double deg, double gain, double *err, double *mag) {
  const int n = SECS * RATE, sym = 160 * UP, cp = 32 * UP;
  const double complex h1 = gain * cexp(I * deg * M_PI / 180.0);
  // noise per sample for SNR in 880 Hz, the signal having power 1
  const double sn = sqrt((double)RATE / 880.0 / SNR);
  float *a = malloc(sizeof(float) * 2 * BLK), *b = malloc(sizeof(float) * 2 * BLK);
  double complex c[NC], sum = 0.0;
  double wr = 1.0, wi = 0.0;
  int got = 0;
  srand(1);
  rade_v2c_stop();

  if (!rade_v2c_start(RATE)) { exit(2); }

  for (int i = 0; i < n; i++) {
    const int k = i % sym, m = i % BLK;

    if (k == 0) {
      for (int j = 0; j < NC; j++) { c[j] = cexp(I * M_PI * (0.5 * (rand() % 4) + 0.25)) / sqrt(NC); }
    }

    double complex s = 0.0;

    // the prefix is the symbol's own end, as each carrier has whole cycles in the 128 samples
    for (int j = 0; j < NC; j++) { s += c[j] * cexp(I * 2.0 * M_PI * (1062.5 + 62.5 * j) * (k - cp) / RATE); }

    s *= cexp(I * 2.0 * M_PI * foff * i / RATE);

    if (bank) { s = conj(s); }           // the upper side arrives mirrored

    const double complex z0 = s + sn * gauss(), z1 = h1 * s + gain * sn * gauss();
    a[2 * m] = (float)creal(z0);
    a[2 * m + 1] = (float)cimag(z0);
    b[2 * m] = (float)creal(z1);
    b[2 * m + 1] = (float)cimag(z1);

    if (m == BLK - 1 && rade_v2c_process(a, b, BLK, bank, 0.0, 1.0, &wr, &wi) && i > SETTLE * RATE) {
      sum += wr + I * wi;
      got++;
    }
  }

  free(a);
  free(b);

  if (!got) { return 0; }

  sum /= got;
  *err = carg(sum * h1) * 180.0 / M_PI;  // the arms add in phase when w * h1 is real and positive
  *mag = 20.0 * log10(cabs(sum) * gain); // equal signal to noise on both: |w| = 1 / gain
  return 1;
}

int main(void) {
  static const double off[] = { -10.0, -6.0, -2.0, 0.0, 2.0, 6.0, 10.0 };
  static const double chan[][2] = { { 0.0, 1.0 }, { 100.0, 1.0 }, { -60.0, 0.5 } };
  int fail = 0;
  printf("RADE V2 correlator: phase error of the weight, degrees (limit 5), and its gain error, dB (limit 2)\n");

  for (int bank = 0; bank < 2; bank++) {
    for (size_t i = 0; i < sizeof(off) / sizeof(off[0]); i++) {
      printf("  bank %d, offset %+5.1f Hz:", bank, off[i]);

      for (size_t j = 0; j < sizeof(chan) / sizeof(chan[0]); j++) {
        double e = 0.0, m = 0.0;
        const int ok = run(bank, off[i], chan[j][0], chan[j][1], &e, &m);
        const int bad = !ok || fabs(e) > 5.0 || fabs(m) > 2.0;

        if (!ok) { printf("  no weight FAIL"); } else { printf("  %+6.1f deg %+5.2f dB%s", e, m, bad ? " FAIL" : ""); }

        fail += bad;
      }

      printf("\n");
    }
  }

  rade_v2c_stop();
  printf("%s: %d of 42 cases failed\n", fail ? "FAIL" : "PASS", fail);
  return fail != 0;
}
