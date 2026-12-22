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
// The WDSP Null dialog: every setting of WDSP 2.20's Adaptive Null
// Estimator, and everything it reports. This is a development console, in
// the spirit of the Guide's Adaptive Null Monitor (8.7.8), for testing on
// air. An operator's version would show far less (the Guide's items 1 to
// 7); which of these earn a place there is what the testing is for.
//
// The settings are written here and nowhere else; wdsp_null.c hands them
// to WDSP.
//
// A window of its own, not piHPSDR's sub_menu (as the Diversity menu is on
// this branch), so the two stay open side by side while comparing.
//

#include <gtk/gtk.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "new_menu.h"
#include "radio.h"
#include "wdsp_null.h"
#include "wdsp_null_ids.h"
#include "wdsp_null_menu.h"

static GtkWidget *dialog = NULL;
static guint status_timer = 0;

static GtkWidget *enable_b, *mode_b, *combine_b, *hold_b, *acquire_b, *premium_b, *cwband_b;
static GtkWidget *tau_b, *thr_b, *guard_b, *half_b;
static GtkWidget *warn_l, *state_l;

enum { S_COH, S_DEPTH, S_APPLIED, S_PB, S_INL, S_DELAY, S_W1, S_W0, S_FRAMES, S_DROP, S_SYNC, S_RESTART,
       S_FFT, S_STEP, S_CMB, S_CMB_SNR, S_CMB_GAIN, S_SRCH, S_SRCH2, S_N
     };
static const char *s_name[S_N] = {
  "Coherence", "Depth", "Applied", "Passband", "Inliers", "Delay", "Multiplier", "Reference W0",
  "Frames", "Dropped", "Sync events", "Restarts", "FFT / bin", "Last step", "Combine",
  "SNR ref / aux", "SNR null / cmb, gain", "Search", "Search (2)"
};
static GtkWidget *s_val[S_N];

static void cleanup(void) {
  if (status_timer != 0) {
    g_source_remove(status_timer);
    status_timer = 0;
  }

  if (dialog != NULL) {
    GtkWidget *tmp = dialog;
    dialog = NULL;
    gtk_widget_destroy(tmp);
    radio_save_state();
  }
}

static gboolean close_cb(void) {
  cleanup();
  return TRUE;
}

static void set(int k, const char *fmt, ...) G_GNUC_PRINTF(2, 3);
static void set(int k, const char *fmt, ...) {
  char buf[128];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  gtk_label_set_text(GTK_LABEL(s_val[k]), buf);
}

static gboolean status_cb(gpointer data) {
  if (dialog == NULL) { return G_SOURCE_REMOVE; }

  double in[WN_INFO_SIZE], ci[WN_CMB_INFO_SIZE], si[WN_SRCH_INFO_SIZE], w0r, w0i, w1r, w1i;
  wdsp_null_info(in);
  wdsp_null_cmb_info(ci);
  wdsp_null_srch_info(si);
  wdsp_null_weights(&w0r, &w0i, &w1r, &w1i);
  char st[96];
  const int state = (int)in[WN_INFO_STATE];

  if (!wdsp_null_exists()) {
    snprintf(st, sizeof(st), "Not started");
  } else if (state == WN_STATE_ACQUIRING && wdsp_null_mode == WN_MODE_PB_NNR) {
    snprintf(st, sizeof(st), "Searching %.0f / %.0f", si[WN_SRCH_GROUP], si[WN_SRCH_NEEDED]);
  } else if (state == WN_STATE_NULLING) {
    snprintf(st, sizeof(st), "Nulling %+.1f dB", in[WN_INFO_PASSBAND]);
  } else {
    snprintf(st, sizeof(st), "%s", wdsp_null_state_name(state, wdsp_null_mode));
  }

  //
  // Combine runs on top of the null, so info[0] stays the null's state
  // ("Nulling") while it combines; its own state is in the Combine info
  // (Guide 8.7.9). With Combine on, say which multipliers are in force.
  //
  if (wdsp_null_exists() && wdsp_null_combine) {
    const int cs = (int)ci[WN_CMB_STATE];
    const size_t len = strlen(st);

    if (cs == WN_CMB_COMBINING) {
      snprintf(st + len, sizeof(st) - len, "; Combining %+.1f dB", ci[WN_CMB_GAIN]);
    } else if (cs == WN_CMB_BASE) {
      snprintf(st + len, sizeof(st) - len, "; Combine: no wanted signal, null only");
    } else if (cs == WN_CMB_WAITING) {
      snprintf(st + len, sizeof(st) - len, "; Combine waiting");
    }
  }

  gtk_label_set_text(GTK_LABEL(state_l), st);
  //
  // The Guide's item 1: the null is heard only while the combiner mixes.
  // Item 7: dropped frames that keep growing mean the processor can't keep
  // up; sync events mean the radio's streams are not aligned.
  //
  const char *warn = "";

  if (radio_is_remote) { warn = "Not available on a client"; }
  else if (!diversity_enabled) { warn = "Diversity is off: the null is not heard"; }
  else if (in[WN_INFO_SYNC] > 0) { warn = "Sync events: the radio's streams are not aligned"; }
  else if (in[WN_INFO_DROPPED] > 0) { warn = "Dropped frames: the processor is not keeping up"; }

  gtk_label_set_text(GTK_LABEL(warn_l), warn);
  set(S_COH, "%.3f", in[WN_INFO_COHERENCE]);
  set(S_DEPTH, "%.1f dB", in[WN_INFO_DEPTH]);
  set(S_APPLIED, "%.1f dB", in[WN_INFO_APPLIED]);
  set(S_PB, "%+.1f dB", in[WN_INFO_PASSBAND]);
  set(S_INL, "%.0f %%", 100.0 * in[WN_INFO_INLIERS]);
  set(S_DELAY, "%.3f us", 1e6 * in[WN_INFO_DELAY]);
  const double m1 = hypot(w1r, w1i), m0 = hypot(w0r, w0i);
  set(S_W1, "%+.1f dB  %+.1f deg", m1 > 0 ? 20.0 * log10(m1) : -999.0, atan2(w1i, w1r) * 180.0 / M_PI);
  set(S_W0, "%+.1f dB  %+.1f deg", m0 > 0 ? 20.0 * log10(m0) : -999.0, atan2(w0i, w0r) * 180.0 / M_PI);
  set(S_FRAMES, "%.0f", in[WN_INFO_FRAMES]);
  set(S_DROP, "%.0f", in[WN_INFO_DROPPED]);
  set(S_SYNC, "%.0f", in[WN_INFO_SYNC]);
  set(S_RESTART, "%.0f", in[WN_INFO_RESTARTS]);
  set(S_FFT, "%.0f / %.1f Hz", in[WN_INFO_NFFT], in[WN_INFO_BINWIDTH]);
  set(S_STEP, "%.3g", in[WN_INFO_LASTSTEP]);
  set(S_CMB, "%s, %.0f bins", wdsp_null_cmb_state_name((int)ci[WN_CMB_STATE]), ci[WN_CMB_BINS]);
  set(S_CMB_SNR, "%+.1f / %+.1f dB", ci[WN_CMB_SNR_REF], ci[WN_CMB_SNR_AUX]);
  set(S_CMB_GAIN, "%+.1f / %+.1f, %+.1f dB", ci[WN_CMB_SNR_BASE], ci[WN_CMB_SNR_CMB], ci[WN_CMB_GAIN]);
  set(S_SRCH, "looks %.0f, group %.0f / %.0f, coh %.2f", si[WN_SRCH_LOOKS], si[WN_SRCH_GROUP],
      si[WN_SRCH_NEEDED], si[WN_SRCH_GROUP_COH]);
  set(S_SRCH2, "best bin %.2f, coherent %.0f, free %.0f, pb %.0f", si[WN_SRCH_BEST_BIN], si[WN_SRCH_COHERENT],
      si[WN_SRCH_FREE], si[WN_SRCH_PB_BINS]);
  return G_SOURCE_CONTINUE;
}

static void sensitivity(void) {
  const int pb = (wdsp_null_mode != WDSP_NULL_FLOOR);
  gtk_widget_set_sensitive(acquire_b, pb);
  gtk_widget_set_sensitive(premium_b, wdsp_null_mode == WDSP_NULL_PB_NNR);
  gtk_widget_set_sensitive(cwband_b, pb);
}

static void enable_cb(GtkWidget *w, gpointer data) {
  wdsp_null_set_enable(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(w)));
}

static void mode_cb(GtkWidget *w, gpointer data) {
  wdsp_null_mode = gtk_combo_box_get_active(GTK_COMBO_BOX(w));
  sensitivity();
  wdsp_null_apply();
}

static void toggle_cb(GtkWidget *w, gpointer data) {
  *(int *)data = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(w));
  wdsp_null_apply();
}

static void premium_cb(GtkWidget *w, gpointer data) {
  wdsp_null_premium = gtk_combo_box_get_active(GTK_COMBO_BOX(w));
  wdsp_null_apply();
}

static void spin_cb(GtkWidget *w, gpointer data) {
  *(double *)data = gtk_spin_button_get_value(GTK_SPIN_BUTTON(w));
  wdsp_null_apply();
}

static void acquire_cb(GtkWidget *w, gpointer data) {
  wdsp_null_acquire();
}

static void restart_cb(GtkWidget *w, gpointer data) {
  wdsp_null_restart();
}

static void copy_cb(GtkWidget *w, gpointer data) {
  wdsp_null_copy_to_manual();
}

static void defaults_cb(GtkWidget *w, gpointer data) {
  // Each set_value calls spin_cb, which writes the setting and applies it.
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(tau_b), WN_DEF_TAU);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(thr_b), WN_DEF_MINCOH);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(guard_b), WN_DEF_GUARD);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(half_b), WN_DEF_HALF);
}

static GtkWidget *bold(const char *text) {
  GtkWidget *l = gtk_label_new(text);
  gtk_widget_set_name(l, "boldlabel");
  gtk_widget_set_halign(l, GTK_ALIGN_END);
  return l;
}

static GtkWidget *spin(double lo, double hi, double stepv, int digits, double *var) {
  GtkWidget *b = gtk_spin_button_new_with_range(lo, hi, stepv);
  gtk_spin_button_set_digits(GTK_SPIN_BUTTON(b), digits);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(b), *var);
  g_signal_connect(b, "value-changed", G_CALLBACK(spin_cb), var);
  return b;
}

static GtkWidget *check(const char *text, int *var) {
  GtkWidget *b = gtk_check_button_new_with_label(text);
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), *var);
  g_signal_connect(b, "toggled", G_CALLBACK(toggle_cb), var);
  return b;
}

static GtkWidget *button(const char *text, GCallback cb) {
  GtkWidget *b = gtk_button_new_with_label(text);
  g_signal_connect(b, "clicked", cb, NULL);
  return b;
}

void wdsp_null_menu(GtkWidget *parent) {
  if (dialog != NULL) {
    gtk_window_present(GTK_WINDOW(dialog));
    return;
  }

  dialog = gtk_dialog_new();
  gtk_window_set_transient_for(GTK_WINDOW(dialog), GTK_WINDOW(parent));
  GtkWidget *headerbar = gtk_header_bar_new();
  gtk_window_set_titlebar(GTK_WINDOW(dialog), headerbar);
  gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(headerbar), TRUE);
  gtk_header_bar_set_title(GTK_HEADER_BAR(headerbar), "piHPSDR - WDSP Null (development)");
  g_signal_connect(dialog, "delete_event", G_CALLBACK(close_cb), NULL);
  g_signal_connect(dialog, "destroy", G_CALLBACK(close_cb), NULL);
  GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
  GtkWidget *grid = gtk_grid_new();
  gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
  gtk_grid_set_column_spacing(GTK_GRID(grid), 5);
  gtk_grid_set_row_spacing(GTK_GRID(grid), 5);
  int row = 0;
  GtkWidget *b = gtk_button_new_with_label("Close");
  gtk_widget_set_name(b, "close_button");
  g_signal_connect(b, "button-press-event", G_CALLBACK(close_cb), NULL);
  gtk_grid_attach(GTK_GRID(grid), b, 0, row, 1, 1);
  warn_l = gtk_label_new("");
  gtk_widget_set_name(warn_l, "boldlabel");
  gtk_grid_attach(GTK_GRID(grid), warn_l, 1, row, 3, 1);
  //
  // Operating controls (the Guide's items 1, 2, 3, 6, plus Restart and Copy)
  //
  row++;
  enable_b = gtk_check_button_new_with_label("WDSP Null on");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(enable_b), wdsp_null_enable);
  g_signal_connect(enable_b, "toggled", G_CALLBACK(enable_cb), NULL);
  gtk_grid_attach(GTK_GRID(grid), enable_b, 0, row, 1, 1);
  mode_b = gtk_combo_box_text_new();
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(mode_b), "Floor (wideband)");
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(mode_b), "Passband (Acquire)");
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(mode_b), "Passband NNR (automatic)");
  gtk_combo_box_set_active(GTK_COMBO_BOX(mode_b), wdsp_null_mode);
  g_signal_connect(mode_b, "changed", G_CALLBACK(mode_cb), NULL);
  gtk_grid_attach(GTK_GRID(grid), mode_b, 1, row, 2, 1);
  combine_b = check("Combine (experimental)", &wdsp_null_combine);
  gtk_grid_attach(GTK_GRID(grid), combine_b, 3, row, 1, 1);
  row++;
  acquire_b = button("Acquire", G_CALLBACK(acquire_cb));
  gtk_grid_attach(GTK_GRID(grid), acquire_b, 0, row, 1, 1);
  hold_b = check("Hold", &wdsp_null_hold);
  gtk_grid_attach(GTK_GRID(grid), hold_b, 1, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), button("Restart", G_CALLBACK(restart_cb)), 2, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), button("Copy to manual", G_CALLBACK(copy_cb)), 3, row, 1, 1);
  //
  // Setup: what the Guide says to leave at the defaults or put on a setup page
  //
  row++;
  gtk_grid_attach(GTK_GRID(grid), bold("NNR model"), 0, row, 1, 1);
  premium_b = gtk_combo_box_text_new();
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(premium_b), "Standard");
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(premium_b), "Premium");
  gtk_combo_box_set_active(GTK_COMBO_BOX(premium_b), wdsp_null_premium);
  g_signal_connect(premium_b, "changed", G_CALLBACK(premium_cb), NULL);
  gtk_grid_attach(GTK_GRID(grid), premium_b, 1, row, 1, 1);
  cwband_b = check("CW: 200-3000 Hz band", &wdsp_null_cw_band);
  gtk_grid_attach(GTK_GRID(grid), cwband_b, 2, row, 2, 1);
  row++;
  gtk_grid_attach(GTK_GRID(grid), bold("Time const (s)"), 0, row, 1, 1);
  tau_b = spin(WN_MIN_TAU, 5.0, 0.01, 3, &wdsp_null_tau);
  gtk_grid_attach(GTK_GRID(grid), tau_b, 1, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), bold("Threshold"), 2, row, 1, 1);
  thr_b = spin(0.0, 1.0, 0.01, 2, &wdsp_null_threshold);
  gtk_grid_attach(GTK_GRID(grid), thr_b, 3, row, 1, 1);
  row++;
  gtk_grid_attach(GTK_GRID(grid), bold("Guard (Hz)"), 0, row, 1, 1);
  guard_b = spin(0.0, 20000.0, 50.0, 0, &wdsp_null_guard);
  gtk_grid_attach(GTK_GRID(grid), guard_b, 1, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), bold("Half-width (Hz)"), 2, row, 1, 1);
  half_b = spin(500.0, 400000.0, 500.0, 0, &wdsp_null_half_width);
  gtk_grid_attach(GTK_GRID(grid), half_b, 3, row, 1, 1);
  row++;
  gtk_grid_attach(GTK_GRID(grid), button("Defaults", G_CALLBACK(defaults_cb)), 3, row, 1, 1);
  //
  // Status: the Guide's items 4 and 5 first, then every diagnostic
  //
  gtk_grid_attach(GTK_GRID(grid), bold("State"), 0, row, 1, 1);
  state_l = gtk_label_new("");
  gtk_widget_set_halign(state_l, GTK_ALIGN_START);
  gtk_grid_attach(GTK_GRID(grid), state_l, 1, row, 2, 1);
  row++;

  for (int k = 0; k < S_N; k++) {
    const int col = (k % 2) * 2;
    gtk_grid_attach(GTK_GRID(grid), bold(s_name[k]), col, row + k / 2, 1, 1);
    s_val[k] = gtk_label_new("");
    gtk_widget_set_halign(s_val[k], GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), s_val[k], col + 1, row + k / 2, 1, 1);
  }

  gtk_container_add(GTK_CONTAINER(content), grid);
  gtk_widget_show_all(dialog);
  sensitivity();
  status_cb(NULL);
  status_timer = g_timeout_add(250, status_cb, NULL);
}
