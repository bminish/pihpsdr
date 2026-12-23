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
// WDSP 2.20's Adaptive Null Estimator (wdsp/anull.c) as a diversity weight
// source: WDSP Guide 8.7.6, "Using the Estimator with Another Combiner".
// The estimator sees the same two streams as our combiner and supplies
// both multipliers; while it is on, rx_add_div_iq_samples() mixes with
// them (out = W0 z0 + W1 z1) instead of the manual or the auto weight.
// Our own engine is still fed as before, so switching back is immediate.
//
// Every estimator setting is exposed (wdsp_null_menu.c). The settings are
// the operator's: only the menu and the props file write them; this
// module reads them and hands them to WDSP.
//
#ifndef _WDSP_NULL_H_
#define _WDSP_NULL_H_

#include "receiver.h"

// Modes, as WDSP numbers them (ANULL_MODE_*)
enum {
  WDSP_NULL_FLOOR = 0,
  WDSP_NULL_PASSBAND,
  WDSP_NULL_PB_NNR
};

//
// Operator settings. Saved in the props file, except wdsp_null_enable and
// wdsp_null_hold, which are operating states and start off.
//
extern int    wdsp_null_enable;       // mix with the estimator's weights
extern int    wdsp_null_mode;         // WDSP_NULL_*
extern int    wdsp_null_combine;      // Combining for diversity (experimental in WDSP)
extern int    wdsp_null_hold;         // SetEXTANULLHold
extern int    wdsp_null_premium;      // NNR model: 0 Standard, 1 Premium
extern int    wdsp_null_cw_band;      // passband modes in CW: NNR's 200-3000 Hz band, not the filter
extern double wdsp_null_tau;          // time constant, s
extern double wdsp_null_threshold;    // minimum coherence
extern double wdsp_null_guard;        // Hz beyond the passband edges
extern double wdsp_null_half_width;   // Hz from the passband centre

// GTK thread: act on the settings above.
extern void wdsp_null_set_enable(int on);
//
// devtest/everything: WDSP Null is on exactly when diversity is enabled and
// the Diversity menu's mode is WDSP; this sets it so. Called wherever
// either changes (diversity_auto_restart(), radio_set_diversity()).
//
extern void wdsp_null_follow_mode(void);
extern void wdsp_null_apply(void);    // mode, combine, hold, model, tau, threshold, band
extern void wdsp_null_acquire(void);
extern void wdsp_null_restart(void);
extern void wdsp_null_copy_to_manual(void);

// Status, for the menu. Each returns 0 (and zeros) until the estimator exists.
extern int  wdsp_null_exists(void);
extern void wdsp_null_info(double *info);      // ANULL_INFO_SIZE (16) values
extern void wdsp_null_cmb_info(double *info);  // ANULL_CMB_INFO_SIZE (8)
extern void wdsp_null_srch_info(double *info); // ANULL_SRCH_INFO_SIZE (8)
extern void wdsp_null_weights(double *w0r, double *w0i, double *w1r, double *w1i);
extern const char *wdsp_null_state_name(int state, int mode);
extern const char *wdsp_null_cmb_state_name(int state);

// Protocol thread, from rx_add_div_iq_samples(): feed one sample pair, get the mix.
extern void wdsp_null_mix(const RECEIVER *rx, double i0, double q0, double i1, double q1,
                          double *i_out, double *q_out);
// The same, as the two weighted arms (W0 z0 and W1 z1) that the mix sums: the ear split's
// Sum/Diff takes their sum in one ear and their difference in the other.
extern void wdsp_null_terms(const RECEIVER *rx, double i0, double q0, double i1, double q1,
                            double *ia, double *qa, double *ib, double *qb);

#ifdef DIVERSITY_CAPTURE
// DEVELOPMENT TOOL: the live record beside a capture (wdsp_null.c); driven by a GTK timer.
extern int wdsp_null_rec_poll(void);
#endif

extern void wdsp_null_save_state(void);
extern void wdsp_null_restore_state(void);

#endif
