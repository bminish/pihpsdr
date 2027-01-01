/* Copyright (C)
* 2026 - Brendan Minish, EI6IZ
*
*   This program is free software: you can redistribute it and/or modify
*   it under the terms of the GNU General Public License as published by
*   the Free Software Foundation, either version 3 of the License, or
*   (at your option) any later version.
*
*   This program is distributed in the hope that it will be useful,
*   but WITHOUT ANY WARRANTY; without even the implied warranty of
*   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*   GNU General Public License for more details.
*
*   You should have received a copy of the GNU General Public License
*   along with this program.  If not, see <https://www.gnu.org/licenses/>.
*
*/

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "rade_pair.h"

#define TAPS_PER_PHASE 8        // the same shape as rade_native.c's decimator, scaled to the rate: 3.2 kHz, stop band by 6 kHz
#define BAND_TAPS      65       // 4 ms delay, the same for both
#define BAND_CENTRE    1468.75  // V2: fourteen carriers, 1062.5 to 1875 Hz
#define BAND_HALF      800.0    // -6 dB; flat over the carriers with +-50 Hz to spare
#define TARGET_RMS     0.7      // about librade's own AGC target

struct rade_pair {
  int decim, ntaps;
  double *taps;                 // decimator
  double *hist[2];              // 2 * ntaps complex samples each: written twice so a window is always contiguous
  int pos, phase;
  double nco_re, nco_im;        // the shift, one for both antennas
  long nco_n;
  double band[BAND_TAPS][2];
  double bhist[2][2 * BAND_TAPS][2];
  int bpos;
  rade_pair_level_t level;
  double alpha;
  double pwr[2];
  long np;
};

static double blackman(int k, int n) {
  return 0.42 - 0.5 * cos(2.0 * M_PI * k / (n - 1)) + 0.08 * cos(4.0 * M_PI * k / (n - 1));
}

static double sinc_lp(double m, double fc) {
  return fabs(m) < 1e-9 ? 2.0 * fc : sin(2.0 * M_PI * fc * m) / (M_PI * m);
}

rade_pair_t *rade_pair_open(int rate, rade_pair_level_t level, double tau_s) {
  if (rate < RADE_PAIR_FS || rate % RADE_PAIR_FS != 0) { return NULL; }
  rade_pair_t *p = calloc(1, sizeof *p);
  if (!p) { return NULL; }
  p->decim = rate / RADE_PAIR_FS;
  p->ntaps = p->decim == 1 ? 1 : TAPS_PER_PHASE * p->decim;
  p->taps = calloc(p->ntaps, sizeof(double));
  p->hist[0] = calloc(4 * (size_t)p->ntaps, sizeof(double));
  p->hist[1] = calloc(4 * (size_t)p->ntaps, sizeof(double));
  if (!p->taps || !p->hist[0] || !p->hist[1]) { rade_pair_close(p); return NULL; }
  if (p->decim == 1) {
    p->taps[0] = 1.0;
  } else {
    double sum = 0.0;
    for (int k = 0; k < p->ntaps; k++) {
      p->taps[k] = sinc_lp(k - 0.5 * (p->ntaps - 1), 3200.0 / rate) * blackman(k, p->ntaps);
      sum += p->taps[k];
    }
    for (int k = 0; k < p->ntaps; k++) { p->taps[k] /= sum; }
  }
  for (int k = 0; k < BAND_TAPS; k++) {
    const double m = k - 0.5 * (BAND_TAPS - 1);
    const double h = sinc_lp(m, BAND_HALF / RADE_PAIR_FS) * blackman(k, BAND_TAPS);
    const double w = 2.0 * M_PI * BAND_CENTRE / RADE_PAIR_FS * m;
    p->band[k][0] = h * cos(w);
    p->band[k][1] = h * sin(w);
  }
  p->nco_re = 1.0;
  p->level = level;
  p->alpha = 1.0 / (tau_s * RADE_PAIR_FS);
  return p;
}

void rade_pair_close(rade_pair_t *p) {
  if (!p) { return; }
  free(p->taps);
  free(p->hist[0]);
  free(p->hist[1]);
  free(p);
}

static void put(double *h, int n, int pos, double re, double im) {
  h[2 * pos] = h[2 * (pos + n)] = re;
  h[2 * pos + 1] = h[2 * (pos + n) + 1] = im;
}

int rade_pair_process(rade_pair_t *p, const double *a, const double *b, int n, double offset, int conj,
                      rade_pair_c *out_a, rade_pair_c *out_b) {
  const double *in[2] = { a, b };
  rade_pair_c *out[2] = { out_a, out_b };
  const int arms = b ? 2 : 1;
  // a signal s Hz above the dial is at -(s + offset) in these samples (diversity_auto.c, "The sign")
  const double w = 2.0 * M_PI * offset / ((double)p->decim * RADE_PAIR_FS);
  const double wr = cos(w), wi = sin(w);
  int no = 0;
  for (int i = 0; i < n; i++) {
    for (int c = 0; c < arms; c++) {
      const double x = in[c][2 * i], y = in[c][2 * i + 1];
      put(p->hist[c], p->ntaps, p->pos, x * p->nco_re - y * p->nco_im, x * p->nco_im + y * p->nco_re);
    }
    const double t = p->nco_re * wr - p->nco_im * wi;
    p->nco_im = p->nco_re * wi + p->nco_im * wr;
    p->nco_re = t;
    if ((++p->nco_n & 1023) == 0) {
      const double g = 1.0 / sqrt(p->nco_re * p->nco_re + p->nco_im * p->nco_im);
      p->nco_re *= g;
      p->nco_im *= g;
    }
    if (++p->pos == p->ntaps) { p->pos = 0; }
    if (++p->phase < p->decim) { continue; }
    p->phase = 0;
    double y[2][2];
    for (int c = 0; c < arms; c++) {
      const double *h = &p->hist[c][2 * p->pos];          // oldest first; the filter is symmetric
      double re = 0.0, im = 0.0;
      for (int k = 0; k < p->ntaps; k++) {
        re += p->taps[k] * h[2 * k];
        im += p->taps[k] * h[2 * k + 1];
      }
      if (conj) { im = -im; }
      put(&p->bhist[c][0][0], BAND_TAPS, p->bpos, re, im);
      const double *bh = &p->bhist[c][p->bpos + 1][0];
      re = im = 0.0;
      for (int k = 0; k < BAND_TAPS; k++) {
        const double *f = p->band[BAND_TAPS - 1 - k];
        re += f[0] * bh[2 * k] - f[1] * bh[2 * k + 1];
        im += f[0] * bh[2 * k + 1] + f[1] * bh[2 * k];
      }
      y[c][0] = re;
      y[c][1] = im;
    }
    if (++p->bpos == BAND_TAPS) { p->bpos = 0; }
    if (arms == 1) { y[1][0] = y[0][0]; y[1][1] = y[0][1]; }
    // the average starts as a plain mean, so the level is right from the first samples
    const double al = p->np < 1.0 / p->alpha ? 1.0 / (double)(p->np + 1) : p->alpha;
    p->np++;
    for (int c = 0; c < 2; c++) { p->pwr[c] += (y[c][0] * y[c][0] + y[c][1] * y[c][1] - p->pwr[c]) * al; }
    const double both = 0.5 * (p->pwr[0] + p->pwr[1]);
    for (int c = 0; c < 2; c++) {
      const double g = TARGET_RMS / sqrt((p->level == RADE_PAIR_EQUAL ? p->pwr[c] : both) + 1e-24);
      out[c][no].re = (float)(g * y[c][0]);
      out[c][no].im = (float)(g * y[c][1]);
    }
    no++;
  }
  return no;
}

void rade_pair_levels(const rade_pair_t *p, float db[2]) {
  for (int c = 0; c < 2; c++) { db[c] = (float)(10.0 * log10(p->pwr[c] + 1e-20)); }
}
