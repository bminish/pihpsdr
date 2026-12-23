/* Copyright (C)
*  2026 - Brendan Minish, EI6IZ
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

//
// WDSP 2.20's Adaptive Null Estimator as a diversity weight source. See
// wdsp_null.h. This file is the console half the WDSP Guide (8.7.5, 8.7.6)
// asks for:
//
// - one estimator, id 1 (upstream's Floor and NNR rows use id 0), two
//   streams, arm 0 the reference, created the
//   first time the operator turns it on and never destroyed while the
//   radio runs (destroy_anullEXT must not race a feed);
// - the passband and the frequency shift follow the receiver, the shift
//   being rx_set_offset()'s (the VFO offset, moved by the sidetone in CW);
//   in the passband modes in CW, optionally NNR's 200-3000 Hz band on the
//   receiver's sideband rather than the operator's narrow filter (Guide
//   8.7.2, 8.7.4);
// - flush on a band change or a step attenuator change, a new sample rate
//   on a rate change;
// - the NNR model by receive mode: voice slots 0/1, CW slots 2/3
//   (Standard/Premium), as receiver.c picks them for NNR;
// - the multipliers applied as WDSP's own mixer applies them: both
//   streams weighted, a change moving in a straight line across one
//   block (div.c, xdiv()).
//
// Threads. The protocol thread calls wdsp_null_mix() for every sample pair;
// it batches WN_BLOCK of them, hands the batch to xanullEXT() and reads the
// weights. Everything the operator does arrives on the GTK thread and goes
// straight to WDSP's setters, which take the estimator's own locks. The one
// thing the protocol thread notices that needs a slow call - a change of
// receive mode between voice and CW, which reloads the NNR network - is
// passed to the GTK thread with g_idle_add(), so a network load never
// stalls the receive path.
//

#include <gtk/gtk.h>
#include <math.h>
#include <string.h>
#include <wdsp.h>

#include "adc.h"
#include "message.h"
#include "mode.h"
#include "property.h"
#include "radio.h"
#include "receiver.h"
#include "vfo.h"
#include "wdsp_null.h"
#include "wdsp_null_ids.h"

#define WN_ID     1        // 0 is the one upstream runs for its Floor and NNR rows
#define WN_BLOCK  1024     // sample pairs per hand-over and per weight ramp

int    wdsp_null_enable     = 0;
int    wdsp_null_mode       = WDSP_NULL_FLOOR;
int    wdsp_null_combine    = 0;
int    wdsp_null_hold       = 0;
int    wdsp_null_premium    = 0;
int    wdsp_null_cw_band    = 1;
double wdsp_null_tau        = WN_DEF_TAU;
double wdsp_null_threshold  = WN_DEF_MINCOH;
double wdsp_null_guard      = WN_DEF_GUARD;
double wdsp_null_half_width = WN_DEF_HALF;

static gint created = 0;          // the estimator exists (atomic)
static gint reset_mix = 0;        // protocol thread: start the mix afresh (atomic)

//
// Protocol-thread state.
//
static double buf0[2 * WN_BLOCK], buf1[2 * WN_BLOCK];
static int    nbuf = 0;
static double cur[4] = { 1.0, 0.0, 0.0, 0.0 };   // W0 re, im, W1 re, im at the block start
static double step[4] = { 0.0, 0.0, 0.0, 0.0 };  // per sample, across the block
static int    last_rate = 0, last_band = -1, last_att0 = 0, last_att1 = 0, last_cw = -1;
static double last_lo = NAN, last_hi = NAN, last_shift = NAN;
static int    slot_wanted = -1;   // NNR slot the receive mode calls for, -1 none pending

#ifdef DIVERSITY_CAPTURE
//
// DEVELOPMENT TOOL (DIVCAP=1 builds only): WDSP Null's live record.
//
// While a diversity capture is recording, every hand-over to the estimator
// (one row per WN_BLOCK sample pairs) is written to a CSV beside the
// capture, with the same stamp: captures/wdsp-null-<stamp>.csv. The capture
// holds the I/Q but nothing of WDSP Null, so this is what says, for the same
// minute, which state the estimator was in, which weight it asked for, which
// weight the batch was mixed with, and what came out:
//   t_s           seconds since the file was opened (protocol thread's clock)
//   batch         hand-overs since the estimator was created (or reset)
//   state ...     GetEXTANULLInfo(), raw (Guide 8.7.8); cmb_* the Combine
//                 figures, s_* the search figures
//   w0r .. w1i    the weights the estimator returned at this hand-over: the
//                 target the next batch ramps to
//   s0r .. s1i    the weights the batch just mixed started from; it ramped
//                 linearly from there to the previous target
//   lo, hi, shift the passband and shift as last handed to the estimator
//   p0/p1/out_db  mean power of the batch: arm 0, arm 1, the mix as applied
//                 (W0 z0 + W1 z1 with the ramp), dB full scale. p0 lets a
//                 replay find this batch in the capture to the sample.
//   lost          rows dropped because the writer fell behind (cumulative)
//   event         filled on rows the GTK thread writes when the operator acts
//                 (enable, Acquire, Restart, any setting); the rest are empty
// The protocol thread fills a ring and never touches the file; a GTK timer
// drains it, so a slow disk cannot stall the receive path.
//
#include <stdarg.h>
#include <stdio.h>
#include "diversity_capture.h"

#define WR_RING 8192

struct wn_row {
  gint64 t_us;
  long   batch;
  int    rate;
  double info[WN_INFO_SIZE], cmb[WN_CMB_INFO_SIZE], srch[WN_SRCH_INFO_SIZE];
  double w[4], start[4];
  double lo, hi, shift;
  double p0, p1, pout;
};

static struct wn_row ring[WR_RING];
static gint   rec_head = 0, rec_tail = 0;   // rows produced, rows written (atomic)
static gint   rec_on = 0;                   // the file is open: produce (atomic)
static gint   rec_lost = 0;
static long   rec_batch = 0;                // protocol thread
static FILE  *rec_fp = NULL;                // GTK thread
static gint64 rec_t0 = 0;
static char   rec_path[600];
static guint  rec_timer_id = 0;

static double rec_db(double p) {
  return p > 0.0 ? 10.0 * log10(p) : -300.0;
}

//
// Protocol thread, at a hand-over, before cur and step move on: the mean
// powers of the batch in buf0/buf1 and of the mix it was given.
//
static void rec_powers(double *p) {
  double s0 = 0.0, s1 = 0.0, so = 0.0;

  for (int k = 0; k < WN_BLOCK; k++) {
    const double i0 = buf0[2 * k], q0 = buf0[2 * k + 1], i1 = buf1[2 * k], q1 = buf1[2 * k + 1];
    const double kk = (double)(k + 1);
    const double w0r = cur[0] + kk * step[0], w0i = cur[1] + kk * step[1];
    const double w1r = cur[2] + kk * step[2], w1i = cur[3] + kk * step[3];
    const double io = (w0r * i0 - w0i * q0) + (w1r * i1 - w1i * q1);
    const double qo = (w0r * q0 + w0i * i0) + (w1r * q1 + w1i * i1);
    s0 += i0 * i0 + q0 * q0;
    s1 += i1 * i1 + q1 * q1;
    so += io * io + qo * qo;
  }

  p[0] = s0 / WN_BLOCK;
  p[1] = s1 / WN_BLOCK;
  p[2] = so / WN_BLOCK;
}

static void rec_push(const RECEIVER *rx, const double *start, const double *tgt, const double *pw) {
  const int head = g_atomic_int_get(&rec_head);

  if (head - g_atomic_int_get(&rec_tail) >= WR_RING) {
    g_atomic_int_inc(&rec_lost);
    return;
  }

  struct wn_row *r = &ring[head % WR_RING];
  r->t_us = g_get_monotonic_time();
  r->batch = rec_batch;
  r->rate = rx->sample_rate;
  GetEXTANULLInfo(WN_ID, r->info);
  GetEXTANULLCombineInfo(WN_ID, r->cmb);
  GetEXTANULLSearchInfo(WN_ID, r->srch);
  memcpy(r->w, tgt, sizeof(r->w));
  memcpy(r->start, start, sizeof(r->start));
  r->lo = last_lo;
  r->hi = last_hi;
  r->shift = last_shift;
  r->p0 = pw[0];
  r->p1 = pw[1];
  r->pout = pw[2];
  g_atomic_int_set(&rec_head, head + 1);
}

static void rec_drain(void) {
  const int head = g_atomic_int_get(&rec_head);
  int tail = g_atomic_int_get(&rec_tail);

  for (; tail != head; tail++) {
    const struct wn_row *r = &ring[tail % WR_RING];
    fprintf(rec_fp, "%.6f,%ld,%d", (double)(r->t_us - rec_t0) * 1e-6, r->batch, r->rate);

    for (int j = 0; j < WN_INFO_SIZE; j++) { fprintf(rec_fp, ",%.6g", r->info[j]); }

    for (int j = 0; j < 4; j++) { fprintf(rec_fp, ",%.8g", r->w[j]); }

    for (int j = 0; j < 4; j++) { fprintf(rec_fp, ",%.8g", r->start[j]); }

    fprintf(rec_fp, ",%.1f,%.1f,%.1f,%.2f,%.2f,%.2f", r->lo, r->hi, r->shift,
            rec_db(r->p0), rec_db(r->p1), rec_db(r->pout));

    for (int j = 0; j < WN_SRCH_INFO_SIZE; j++) { fprintf(rec_fp, ",%.6g", r->srch[j]); }

    for (int j = 0; j < WN_CMB_INFO_SIZE; j++) { fprintf(rec_fp, ",%.6g", r->cmb[j]); }

    fprintf(rec_fp, ",%d,\n", g_atomic_int_get(&rec_lost));
  }

  g_atomic_int_set(&rec_tail, tail);
}

//
// GTK thread: a row that says what the operator did, after the rows before it.
//
static void rec_event(const char *fmt, ...) {
  if (rec_fp == NULL) { return; }

  rec_drain();
  char text[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(text, sizeof(text), fmt, ap);
  va_end(ap);
  // 3 leading columns + 16 info + 8 weights + 6 + 8 search + 8 combine + lost = 50 before the event
  fprintf(rec_fp, "%.6f", (double)(g_get_monotonic_time() - rec_t0) * 1e-6);

  for (int j = 1; j < 50; j++) { fputc(',', rec_fp); }

  fprintf(rec_fp, ",\"%s\"\n", text);
}

static void rec_settings(const char *why) {
  rec_event("%s: enable %d mode %d combine %d hold %d premium %d cw_band %d tau %g threshold %g guard %g half %g",
            why, wdsp_null_enable, wdsp_null_mode, wdsp_null_combine, wdsp_null_hold, wdsp_null_premium,
            wdsp_null_cw_band, wdsp_null_tau, wdsp_null_threshold, wdsp_null_guard, wdsp_null_half_width);
}

static void rec_open(void) {
  //
  // captures/divcap-<stamp>.divc -> captures/wdsp-null-<stamp>.csv
  //
  const char *cap = diversity_capture_path();
  const char *base = strrchr(cap, '/');
  const char *stamp = strstr(base ? base : cap, "divcap-");

  if (stamp == NULL) { return; }

  const int dirlen = base ? (int)(base - cap) : 0;
  snprintf(rec_path, sizeof(rec_path), "%.*s%swdsp-null-%.15s.csv", dirlen, cap, dirlen ? "/" : "",
           stamp + strlen("divcap-"));
  rec_fp = fopen(rec_path, "w");

  if (rec_fp == NULL) {
    t_perror("wdsp_null record: fopen");
    return;
  }

  fprintf(rec_fp, "t_s,batch,rate,state,coherence,depth,applied,passband,inliers,delay,frames,dropped,sync,"
          "mag,phase,restarts,nfft,binwidth,laststep,w0r,w0i,w1r,w1i,s0r,s0i,s1r,s1i,lo,hi,shift,"
          "p0_db,p1_db,out_db,s_looks,s_group,s_needed,s_group_coh,s_best_bin,s_coherent,s_free,s_pb_bins,"
          "cmb_state,cmb_snr_ref,cmb_snr_aux,cmb_snr_base,cmb_snr_cmb,cmb_gain,cmb_bins,cmb_7,lost,event\n");
  rec_t0 = g_get_monotonic_time();
  g_atomic_int_set(&rec_tail, g_atomic_int_get(&rec_head));
  g_atomic_int_set(&rec_lost, 0);
  g_atomic_int_set(&rec_on, 1);
  t_print("%s: WDSP Null record %s\n", __func__, rec_path);
  rec_settings("start");
}

//
// GTK thread: open the record when a capture starts, drain it while it
// runs, close it when the capture stops. Public so the host test can drive
// it without a main loop.
//
int wdsp_null_rec_poll(void) {
  if (rec_fp == NULL && div_capture_active && g_atomic_int_get(&created)) { rec_open(); }

  if (rec_fp == NULL) { return 0; }

  if (!div_capture_active) {
    g_atomic_int_set(&rec_on, 0);
    rec_drain();
    rec_settings("stop");
    fclose(rec_fp);
    rec_fp = NULL;
    t_print("%s: WDSP Null record closed, %d rows lost\n", __func__, g_atomic_int_get(&rec_lost));
    return 0;
  }

  rec_drain();
  return 1;
}

static gboolean rec_timer(gpointer data) {
  (void)data;
  wdsp_null_rec_poll();
  return G_SOURCE_CONTINUE;
}
#endif

static int is_cw(int mode) {
  return mode == modeCWL || mode == modeCWU;
}

static int nnr_slot(int cw) {
  return (cw ? 2 : 0) + (wdsp_null_premium ? 1 : 0);
}

//
// The passband, and the shift, in the estimator's convention: the RX
// filter's edges plus rx_set_offset()'s shift.
//
static void rx_band(const RECEIVER *rx, double *lo, double *hi, double *shift) {
  const int id = rx->id;
  const int mode = vfo[id].mode;
  double off = (double)vfo[id].offset;

  if (mode == modeCWU) {
    off -= (double)cw_keyer_sidetone_frequency;
  } else if (mode == modeCWL) {
    off += (double)cw_keyer_sidetone_frequency;
  }

  *shift = off;

  if (wdsp_null_mode != WDSP_NULL_FLOOR && wdsp_null_cw_band && is_cw(mode)) {
    // Guide 8.7.2: a CW filter is too narrow for the passband modes
    if (mode == modeCWL) {
      *lo = -3000.0 + off;
      *hi = -200.0 + off;
    } else {
      *lo = 200.0 + off;
      *hi = 3000.0 + off;
    }
  } else {
    *lo = (double)rx->filter_low + off;
    *hi = (double)rx->filter_high + off;
  }
}

static gboolean slot_idle(gpointer data) {
  //
  // The model first, then the mode: a change of both starts the estimator
  // over only once (Guide 8.7.5).
  //
  if (g_atomic_int_get(&created)) {
    SetEXTANULLNNRModel(WN_ID, GPOINTER_TO_INT(data));
    SetEXTANULLMode(WN_ID, wdsp_null_mode);
#ifdef DIVERSITY_CAPTURE
    rec_event("nnr model slot %d (receive mode change)", GPOINTER_TO_INT(data));
#endif
  }

  return G_SOURCE_REMOVE;
}

//
// Once per block, on the protocol thread: follow the receiver.
//
static void follow(const RECEIVER *rx) {
  const int id = rx->id;

  if (rx->sample_rate != last_rate) {
    SetEXTANULLSamplerate(WN_ID, rx->sample_rate);
    flush_anullEXT(WN_ID);
    last_rate = rx->sample_rate;
  }

  if (vfo[id].band != last_band || adc[0].attenuation != last_att0 || adc[1].attenuation != last_att1) {
    if (last_band >= 0) { flush_anullEXT(WN_ID); }

    last_band = vfo[id].band;
    last_att0 = adc[0].attenuation;
    last_att1 = adc[1].attenuation;
  }

  double lo, hi, shift;
  rx_band(rx, &lo, &hi, &shift);

  if (lo != last_lo || hi != last_hi || shift != last_shift) {
    SetEXTANULLPassband(WN_ID, lo, hi);
    SetEXTANULLShift(WN_ID, shift);
    last_lo = lo;
    last_hi = hi;
    last_shift = shift;
  }

  const int cw = is_cw(vfo[id].mode);

  if (cw != last_cw) {
    last_cw = cw;
    const int slot = nnr_slot(cw);

    if (slot != slot_wanted) {
      slot_wanted = slot;
      g_idle_add(slot_idle, GINT_TO_POINTER(slot));
    }
  }
}

void wdsp_null_mix(const RECEIVER *rx, double i0, double q0, double i1, double q1,
                   double *i_out, double *q_out) {
  double ia, qa, ib, qb;
  wdsp_null_terms(rx, i0, q0, i1, q1, &ia, &qa, &ib, &qb);
  *i_out = ia + ib;
  *q_out = qa + qb;
}

void wdsp_null_terms(const RECEIVER *rx, double i0, double q0, double i1, double q1,
                     double *ia, double *qa, double *ib, double *qb) {
  if (!g_atomic_int_get(&created)) {
    *ia = i0;
    *qa = q0;
    *ib = 0.0;
    *qb = 0.0;
    return;
  }

  if (g_atomic_int_compare_and_exchange(&reset_mix, 1, 0)) {
    nbuf = 0;
    cur[0] = 1.0;
    cur[1] = cur[2] = cur[3] = 0.0;
    memset(step, 0, sizeof(step));
    last_lo = last_hi = last_shift = NAN;   // hand the passband over again
#ifdef DIVERSITY_CAPTURE
    rec_batch = 0;
#endif
  }

  //
  // The weight for this sample, on the straight line from the block's
  // start to the latest answer (xdiv() in div.c does the same).
  //
  const double k = (double)(nbuf + 1);
  const double w0r = cur[0] + k * step[0], w0i = cur[1] + k * step[1];
  const double w1r = cur[2] + k * step[2], w1i = cur[3] + k * step[3];
  *ia = w0r * i0 - w0i * q0;
  *qa = w0r * q0 + w0i * i0;
  *ib = w1r * i1 - w1i * q1;
  *qb = w1r * q1 + w1i * i1;
  buf0[2 * nbuf] = i0;
  buf0[2 * nbuf + 1] = q0;
  buf1[2 * nbuf] = i1;
  buf1[2 * nbuf + 1] = q1;

  if (++nbuf < WN_BLOCK) { return; }

  nbuf = 0;
#ifdef DIVERSITY_CAPTURE
  double rec_start[4] = { 0.0 }, rec_pw[3] = { 0.0 };
  const int recording = g_atomic_int_get(&rec_on);

  if (recording) {
    memcpy(rec_start, cur, sizeof(rec_start));
    rec_powers(rec_pw);
  }

#endif

  for (int j = 0; j < 4; j++) { cur[j] += WN_BLOCK * step[j]; }

  follow(rx);
  double *in[2] = { buf0, buf1 };
  xanullEXT(WN_ID, WN_BLOCK, in);
  double Iw[2], Qw[2];
  GetEXTANULLWeights(WN_ID, Iw, Qw);
  const double tgt[4] = { Iw[0], Qw[0], Iw[1], Qw[1] };
#ifdef DIVERSITY_CAPTURE

  if (recording) { rec_push(rx, rec_start, tgt, rec_pw); }

  rec_batch++;
#endif

  for (int j = 0; j < 4; j++) { step[j] = (tgt[j] - cur[j]) / WN_BLOCK; }
}

void wdsp_null_apply(void) {
  if (!g_atomic_int_get(&created)) { return; }

  SetEXTANULLTau(WN_ID, wdsp_null_tau);
  SetEXTANULLThreshold(WN_ID, wdsp_null_threshold);
  SetEXTANULLEstBand(WN_ID, wdsp_null_guard, wdsp_null_half_width);
  SetEXTANULLHold(WN_ID, wdsp_null_hold);
  SetEXTANULLCombine(WN_ID, wdsp_null_combine);
  //
  // The model for the receive mode in force, then the mode (Guide 8.7.5).
  //
  const int cw = (receiver[0] != NULL) ? is_cw(vfo[receiver[0]->id].mode) : 0;
  SetEXTANULLNNRModel(WN_ID, nnr_slot(cw));
  SetEXTANULLMode(WN_ID, wdsp_null_mode);
  last_lo = last_hi = last_shift = NAN;   // the CW band rule may have changed
#ifdef DIVERSITY_CAPTURE
  rec_settings("settings");
#endif
}

void wdsp_null_set_enable(int on) {
  if (radio_is_remote || receiver[0] == NULL) { return; }

  wdsp_null_enable = on;

  if (on && !g_atomic_int_get(&created)) {
    create_anullEXT(WN_ID, 0, 2, 0, receiver[0]->sample_rate);
    last_rate = receiver[0]->sample_rate;
    g_atomic_int_set(&created, 1);
    t_print("%s: WDSP adaptive null estimator created, %d Hz\n", __func__, last_rate);
#ifdef DIVERSITY_CAPTURE

    if (rec_timer_id == 0) { rec_timer_id = g_timeout_add(100, rec_timer, NULL); }

#endif
  }

  if (!g_atomic_int_get(&created)) { return; }

  if (on) {
    wdsp_null_apply();
    g_atomic_int_set(&reset_mix, 1);
  }

  SetEXTANULLRun(WN_ID, on ? 1 : 0);
#ifdef DIVERSITY_CAPTURE
  rec_event("enable %d", on);
#endif
}

void wdsp_null_follow_mode(void) {
  const int want = diversity_enabled && div_auto_mode == DIV_WDSP && !radio_is_remote;

  if (want != wdsp_null_enable) { wdsp_null_set_enable(want); }
}

void wdsp_null_acquire(void) {
  if (g_atomic_int_get(&created)) { SetEXTANULLAcquire(WN_ID); }

#ifdef DIVERSITY_CAPTURE
  rec_event("acquire");
#endif
}

void wdsp_null_restart(void) {
  if (g_atomic_int_get(&created)) { flush_anullEXT(WN_ID); }

#ifdef DIVERSITY_CAPTURE
  rec_event("restart");
#endif
}

void wdsp_null_copy_to_manual(void) {
  double w0r, w0i, w1r, w1i;
  wdsp_null_weights(&w0r, &w0i, &w1r, &w1i);
  const double den = w0r * w0r + w0i * w0i;

  if (den <= 0.0) { return; }

  // The manual combiner weights arm 1 only: take W1 / W0 (Guide 8.7.9).
  const double wr = (w1r * w0r + w1i * w0i) / den;
  const double wi = (w1i * w0r - w1r * w0i) / den;
  const double mag = hypot(wr, wi);

  if (mag <= 0.0) { return; }

  radio_set_diversity_gain(20.0 * log10(mag));
  radio_set_diversity_phase(atan2(wi, wr) * 180.0 / M_PI);
#ifdef DIVERSITY_CAPTURE
  rec_event("copy to manual: %.2f dB %.1f deg", 20.0 * log10(mag), atan2(wi, wr) * 180.0 / M_PI);
#endif
}

int wdsp_null_exists(void) {
  return g_atomic_int_get(&created);
}

void wdsp_null_info(double *info) {
  if (g_atomic_int_get(&created)) { GetEXTANULLInfo(WN_ID, info); }
  else { memset(info, 0, WN_INFO_SIZE * sizeof(double)); }
}

void wdsp_null_cmb_info(double *info) {
  if (g_atomic_int_get(&created)) { GetEXTANULLCombineInfo(WN_ID, info); }
  else { memset(info, 0, WN_CMB_INFO_SIZE * sizeof(double)); }
}

void wdsp_null_srch_info(double *info) {
  if (g_atomic_int_get(&created)) { GetEXTANULLSearchInfo(WN_ID, info); }
  else { memset(info, 0, WN_SRCH_INFO_SIZE * sizeof(double)); }
}

void wdsp_null_weights(double *w0r, double *w0i, double *w1r, double *w1i) {
  double Iw[2] = { 1.0, 0.0 }, Qw[2] = { 0.0, 0.0 };

  if (g_atomic_int_get(&created)) { GetEXTANULLWeights(WN_ID, Iw, Qw); }

  *w0r = Iw[0];
  *w0i = Qw[0];
  *w1r = Iw[1];
  *w1i = Qw[1];
}

//
// The wording the Guide suggests for info[0] (8.7.8).
//
const char *wdsp_null_state_name(int state, int mode) {
  switch (state) {
  case WN_STATE_OFF:
    return "Off";

  case WN_STATE_ACQUIRING:
    return mode == WN_MODE_FLOOR ? "Starting" : mode == WN_MODE_PASSBAND ? "Acquiring" : "Searching";

  case WN_STATE_NULLING:
    return "Nulling";

  case WN_STATE_LOWCOH:
    return "No local noise";

  case WN_STATE_HELD:
    return "Held";

  case WN_STATE_UNACQUIRED:
    return mode == WN_MODE_PB_NNR ? "NNR unavailable" : "Press Acquire";

  case WN_STATE_OBSCURED:
    return "Holding";
  }

  return "?";
}

const char *wdsp_null_cmb_state_name(int state) {
  switch (state) {
  case WN_CMB_OFF:
    return "Off";

  case WN_CMB_WAITING:
    return "Waiting";

  case WN_CMB_BASE:
    return "Null only";

  case WN_CMB_COMBINING:
    return "Combining";
  }

  return "?";
}

void wdsp_null_save_state(void) {
  if (radio_is_remote) { return; }

  SetPropI0("wdsp_null_mode",       wdsp_null_mode);
  SetPropI0("wdsp_null_combine",    wdsp_null_combine);
  SetPropI0("wdsp_null_premium",    wdsp_null_premium);
  SetPropI0("wdsp_null_cw_band",    wdsp_null_cw_band);
  SetPropF0("wdsp_null_tau",        wdsp_null_tau);
  SetPropF0("wdsp_null_threshold",  wdsp_null_threshold);
  SetPropF0("wdsp_null_guard",      wdsp_null_guard);
  SetPropF0("wdsp_null_half_width", wdsp_null_half_width);
}

void wdsp_null_restore_state(void) {
  GetPropI0("wdsp_null_mode",       wdsp_null_mode);
  GetPropI0("wdsp_null_combine",    wdsp_null_combine);
  GetPropI0("wdsp_null_premium",    wdsp_null_premium);
  GetPropI0("wdsp_null_cw_band",    wdsp_null_cw_band);
  GetPropF0("wdsp_null_tau",        wdsp_null_tau);
  GetPropF0("wdsp_null_threshold",  wdsp_null_threshold);
  GetPropF0("wdsp_null_guard",      wdsp_null_guard);
  GetPropF0("wdsp_null_half_width", wdsp_null_half_width);

  if (wdsp_null_mode < WDSP_NULL_FLOOR || wdsp_null_mode > WDSP_NULL_PB_NNR) { wdsp_null_mode = WDSP_NULL_FLOOR; }

  if (wdsp_null_tau < WN_MIN_TAU) { wdsp_null_tau = WN_MIN_TAU; }

  if (wdsp_null_guard < 0.0) { wdsp_null_guard = 0.0; }
}
