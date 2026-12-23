/*
 * The ear split's sample path (rx_add_div_iq_samples() in receiver.c),
 * compiled from the radio's own source with WDSP and the engine stubbed.
 *
 * Under the split WDSP's mixer does not run, so what upstream does once
 * per mixer buffer - offer the raw pair to our engine, or run WDSP's
 * Adaptive Null Estimator in Floor and NNR - has to be done beside it.
 * Checked in every mode, split off, per ear and sum/difference:
 *   - the engine is offered every pair once, in order, across changes of
 *     the split;
 *   - the estimator runs in Floor and NNR only, and its weights are the
 *     ones the ears are made with;
 *   - each ear gets what it should;
 *   - after a transmission the asked-for number of samples is silenced.
 */
#include <gtk/gtk.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "mode.h"
#include "receiver.h"
#include "adc.h"
#include "radio.h"

#include "wdsp_null.h"

#undef ASSERT_SERVER
#define ASSERT_SERVER(...)
#define N 1024

RECEIVER *receiver[8];
int receivers = 1, div_auto_mode, div_split, div_split_on;
volatile int div_split_realign;

static double b[2][2][2 * N], wI[2], wQ[2];
static double mixI[2] = { 1, 0 }, mixQ[2];
static long fed, bad_order, anulls, mixes;
static int ears[2];
static double last[2][2 * N];

void SetEXTDIVRotate(int id, int nr, double *I, double *Q) { memcpy(mixI, I, 16); memcpy(mixQ, Q, 16); }
void flush_divEXT(int id) { }
void xanullEXT(int id, int n, double **in) { anulls++; }
void GetEXTANULLWeights(int id, double *I, double *Q) { memcpy(I, wI, 16); memcpy(Q, wQ, 16); }
void xdivEXT(int id, int n, double **in, double *out) {
  mixes++;
  for (int i = 0; i < n; i++) {
    out[2*i] = out[2*i+1] = 0;
    for (int a = 0; a < 2; a++) {
      out[2*i]     += mixI[a] * in[a][2*i] - mixQ[a] * in[a][2*i+1];
      out[2*i + 1] += mixI[a] * in[a][2*i+1] + mixQ[a] * in[a][2*i];
    }
  }
}
/* arm 0 I is the running count, so a lost, doubled or swapped pair shows */
void diversity_auto_sample(double *c0, double *c1, int n) {
  for (int i = 0; i < n; i++) {
    if (c0[2*i] != (double)fed || c1[2*i] != 0.5 * fed) { bad_order++; }
    fed++;
  }
}
/* WDSP Null, stubbed with fixed weights: arm 0 as it is, arm 1 times -0.5 */
int wdsp_null_enable;
static long wnfed;
void wdsp_null_terms(const RECEIVER *rx, double i0, double q0, double i1, double q1,
                     double *ia, double *qa, double *ib, double *qb) {
  wnfed++;
  *ia = i0; *qa = q0; *ib = -0.5 * i1; *qb = -0.5 * q1;
}
void wdsp_null_mix(const RECEIVER *rx, double i0, double q0, double i1, double q1, double *i, double *q) {
  double ia, qa, ib, qb;
  wdsp_null_terms(rx, i0, q0, i1, q1, &ia, &qa, &ib, &qb);
  *i = ia + ib; *q = qa + qb;
}
static void rx_full_buffer(RECEIVER *rx) {
  ears[rx->id]++;
  memcpy(last[rx->id], rx->iq_input_buffer, sizeof(last[0]));
}

#include "split_path.inc"

static long sent;
static void feed(int n) {
  for (int i = 0; i < n; i++, sent++) { rx_add_div_iq_samples(sent, 1.0, 0.5 * sent, -2.0); }
}

static int fails;
static void expect(int ok, const char *mode, const char *what) {
  if (!ok) { printf("  FAIL: %-6s %s\n", mode, what); fails++; }
}

int main(void) {
  static RECEIVER r[2];
  static const char *mn[] = { "Manual", "Floor", "NNR", "Sum", "Null", "Best", "WDSP" };
  static const char *sn[] = { "off", "raw", "sum/diff" };
  static double iq[2][2 * N];

  for (int k = 0; k < 2; k++) {
    r[k].id = k; r[k].buffer_size = N; r[k].iq_input_buffer = iq[k];
    r[k].div0_input_buffer = b[k][0]; r[k].div1_input_buffer = b[k][1];
    receiver[k] = &r[k];
  }

  for (int m = DIV_MANUAL; m <= DIV_WDSP; m++) {
    const int wdsp = (m == DIV_WDSP_FLOOR || m == DIV_WDSP_NNR);
    const int wn = (m == DIV_WDSP);
    div_auto_mode = m;
    wdsp_null_enable = wn;
    sent = fed = bad_order = 0;
    /* two different weights: what the estimator gives, what was set */
    wI[0] = 0.9; wQ[0] = 0.1; wI[1] = -0.3; wQ[1] = 0.4;

    static const int order[] = { DIV_SPLIT_OFF, DIV_SPLIT_RAW, DIV_SPLIT_SUMDIFF, DIV_SPLIT_RAW, DIV_SPLIT_OFF };

    for (int q = 0; q < 5; q++) {
      const int sp = order[q];
      rx_set_div_rot(0.8, 0.5, -0.25);
      div_split = sp; div_split_on = (sp != DIV_SPLIT_OFF);
      div_split_realign = 0;
      r[1].samples = r[0].samples;
      anulls = mixes = wnfed = 0; ears[0] = ears[1] = 0;
      feed(4 * N);
      expect(anulls == (wdsp ? 4 : 0), mn[m], "estimator runs once a buffer, in Floor and NNR only");
      expect(mixes == (sp == DIV_SPLIT_OFF && !wn ? 4 : 0), mn[m], "WDSP's mixer runs only with the split and WDSP Null off");
      expect(wnfed == (wn && sp != DIV_SPLIT_RAW ? 4 * N : 0), mn[m], "WDSP Null is fed every pair in its own mode, except per ear");
      expect(ears[0] == 4 && ears[1] == (sp == DIV_SPLIT_OFF ? 0 : 4), mn[m], "each ear gets its buffers");
      /* the last buffer: made with the estimator's weights in Floor/NNR */
      const double I0 = wn ? 1.0 : wdsp ? 0.9 : 0.8, Q0 = wdsp ? 0.1 : 0.0;
      const double I1 = wn ? -0.5 : wdsp ? -0.3 : 0.4, Q1 = wn ? 0.0 : wdsp ? 0.4 : -0.2;
      double e = 0;

      for (int i = 0; i < N - 1; i++) {
        const double x0 = sent - N + i, y0 = 1, x1 = 0.5 * x0, y1 = -2;
        const double a = I0*x0 - Q0*y0, c = I0*y0 + Q0*x0, d = I1*x1 - Q1*y1, f = I1*y1 + Q1*x1;
        const int raw = (sp == DIV_SPLIT_RAW);
        e += fabs(last[0][2*i] - (raw ? x0 : a + d)) + fabs(last[0][2*i+1] - (raw ? y0 : c + f));
        if (sp != DIV_SPLIT_OFF) {
          e += fabs(last[1][2*i] - (raw ? x1 : a - d)) + fabs(last[1][2*i+1] - (raw ? y1 : c - f));
        }
      }

      char what[80];
      snprintf(what, sizeof what, "split %s: the ears are right (error %.3g)", sn[sp], e);
      expect(e < 1e-6, mn[m], what);
    }

    expect(fed == sent && bad_order == 0, mn[m], "the engine is offered every pair once, in order");
    printf("%-6s: %ld pairs fed, %ld offered, %ld out of order\n", mn[m], sent, fed, bad_order);
  }

  /* the silence after a transmission: samples, not halves of them */
  for (int sp = DIV_SPLIT_OFF; sp <= DIV_SPLIT_SUMDIFF; sp++) {
    div_auto_mode = DIV_MANUAL; div_split = sp; div_split_on = (sp != DIV_SPLIT_OFF);
    rx_set_div_rot(1.0, 0.0, 0.0);
    feed(N);
    r[0].txrxcount = r[1].txrxcount = 0; r[0].txrxmax = r[1].txrxmax = 300;
    feed(N);
    int z = 0;
    while (z < N && last[0][2*z] == 0 && last[0][2*z+1] == 0) { z++; }
    printf("silence after TX, split %s: %d samples (asked 300)\n", sn[sp], z);
    expect(z == 300, "TX/RX", "silenced samples");
    r[0].txrxmax = r[1].txrxmax = 0;
  }

  printf("%s\n", fails ? "FAIL" : "PASS");
  return fails != 0;
}
