/* Copyright (C)
*  2016 - John Melton, G0ORX/N6LYT
*  2025 - Christoph van Wüllen, DL1YCF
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

#include <gtk/gtk.h>
#include <math.h>
#include <glib/gstdio.h>

#include "client_server.h"
#include "diversity_auto.h"
#include "message.h"
#include "mode.h"
#include "new_menu.h"
#include "radio.h"
#ifdef RADE_NATIVE
#include "rade_native.h"
#endif
#include "rade_correlator.h"
#include "receiver.h"
#include "vfo.h"
#include "wdsp_null_menu.h"

#ifdef DIVERSITY_CAPTURE
  //
  // DEVELOPMENT TOOL - remove with the rest of the capture instrument.
  // See test/diversity/devtools/README.md.
  //
  #include "diversity_capture.h"
  #include "ear_record.h"
#endif

//
// These texts contain useful information that must go to the manual,
// but as they stand they pop up a window that is too large and
// covers important parts of the menu
//
#define gtk_widget_set_tooltip_text(x,y)

static GtkWidget *dialog = NULL;
static GtkWidget *gain_coarse_scale = NULL;
static GtkWidget *gain_fine_scale = NULL;
static GtkWidget *phase_fine_scale = NULL;
static GtkWidget *phase_coarse_scale = NULL;

static GtkWidget *auto_btn = NULL;
static GtkWidget *tau_scale = NULL;     // the Averaging slider
static GtkWidget *ref_combo = NULL;     // the "Measure on" combo
static GtkWidget *win_width_btn = NULL;
static GtkWidget *win_centre_btn = NULL;
static GtkWidget *coh_scale = NULL;
static GtkWidget *mcontainer = NULL;
static GtkWidget *acontainer = NULL;
static GtkWidget *wcontainer = NULL;   // devtest/everything: the WDSP Null panel
static GtkWidget *coh_label = NULL;
static GtkWidget *arm_label = NULL;
static GtkWidget *hold_b = NULL;
static GtkWidget *enable_b = NULL;
static GtkWidget *split_combo = NULL;
#ifdef DIVERSITY_CAPTURE
static GtkWidget *wav_b = NULL;
#endif
static GtkWidget *balance_scale = NULL;
static GtkWidget *agc_link_check = NULL;
static GtkWidget *att_scale[2] = { NULL, NULL };
static GtkWidget *att_cal_status = NULL;
static guint      att_cal_timer = 0;

static void hold_cb(GtkWidget *widget, gpointer data);

#ifdef DIVERSITY_CAPTURE
//
// ===================================================================
//  LOCAL TEST AID - NOT PART OF THE DIVERSITY FEATURE (LT-027).
//  Compiled only under "make DIVCAP=1", never sent upstream. The old
//  "Level output" tick, so that the level normaliser can be switched off
//  to compare with it; normal builds always level (LC-055). Delete this
//  block, the one in the teardown, the one in the status tick and the one
//  beside the objective combo to remove it; remove.sh does.
// ===================================================================
//
// Radio-side only: not on the wire, so it is insensitive on a client. It
// is greyed out whenever the normaliser is not acting - diversity off,
// Manual, Null, RADE V1 or a remote client - so it never looks like it does
// something it does not (see div_norm_refresh()).
//
extern int div_auto_normalise;
static GtkWidget *level_b = NULL;

static void div_level_sensitive(void) {
  if (level_b == NULL) { return; }

  const int active = !radio_is_remote && diversity_enabled
                     && (div_auto_mode == DIV_AUTO_SUM || div_auto_mode == DIV_AUTO_BEST)
                     && !DIV_REF_IS_RADE(div_auto_ref);

  if (gtk_widget_get_sensitive(level_b) != active) { gtk_widget_set_sensitive(level_b, active); }
}

static void normalise_cb(GtkWidget *widget, gpointer data) {
  (void)data;
  div_auto_normalise = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(widget));
}
#endif

//
// The Averaging slider is geometric, not linear.
//
// The control spans 0.2 to 6 s and the interesting part of it is the
// short end: Null wants the shortest average that still passes the
// coherence gate, and the difference between 0.2 and 0.5 s is worth more
// than the difference between 4 and 6 s. It stops at 6 s because nothing
// measured gains from more: over 70 wideband captures the best fixed
// value up to 10 s is worth +0.04 dB over capping at 6 s, and the RADE
// decode scores show no trend (docs/test-findings.md, T-019). Laid out
// geometrically - equal ratio per pixel, which is the natural spacing for
// a time constant - the short end gets the travel. See Findings 18 and 21
// in docs/diversity-measurements.md.
//
// The widget therefore carries a position, 0 to DIV_TAU_STEPS, and the
// two functions below convert. A thousand steps over a 30:1 range is
// a third of a percent a step, so a round trip through the widget moves tau
// by less than a fifth of a percent.
//
#define DIV_TAU_MIN     0.2
#define DIV_TAU_MAX     6.0
#define DIV_TAU_STEPS  1000.0

static double div_tau_from_pos(double pos) {
  return DIV_TAU_MIN * pow(DIV_TAU_MAX / DIV_TAU_MIN, pos / DIV_TAU_STEPS);
}

static double div_tau_to_pos(double tau) {
  if (tau < DIV_TAU_MIN) { tau = DIV_TAU_MIN; }

  if (tau > DIV_TAU_MAX) { tau = DIV_TAU_MAX; }

  return DIV_TAU_STEPS * log(tau / DIV_TAU_MIN) / log(DIV_TAU_MAX / DIV_TAU_MIN);
}

//
//
// The "Measure on" list.
//
// The rows are the DIV_REF_* values in order (diversity_auto.h), so a row
// is a reference and needs no conversion. A reference that is added goes on
// the end of the enum and gets a label here.
//

static double gain_coarse, gain_fine;
static double phase_coarse, phase_fine;

static guint status_timer = 0;

//
// Ship the whole control state whenever any one control moves.
//
// One message rather than one per control: the block is small, it is
// idempotent, and it lets the radio work out what the change means by
// comparing against what it has - so the client never has to reason about
// restarts, resets or which objectives are 180 degrees apart. The action
// byte carries the one control that changes no setting.
//
static void div_send_settings(int action) {
  DIV_SETTINGS set;
  diversity_auto_get_settings(&set);

  if (radio_is_remote) {
    send_div_settings(cl_sock_tcp, &set, action);
  } else if (remoteclient.running) {
    //
    // The other direction: someone moved a control on the radio's own
    // panel and a client is watching. It adopts rather than acts, so the
    // action byte is not passed on - the radio has already done it.
    //
    send_div_settings(remoteclient.sock_tcp, &set, DIV_ACTION_NONE);
  }
}

#ifdef DIVERSITY_CAPTURE
//
// ===================================================================
//  DEVELOPMENT TOOL - NOT PART OF THE DIVERSITY FEATURE.
//  Compiled only under "make DIVCAP=1", never sent upstream. Delete
//  this block, the #include near the top, the one in cleanup(), the one
//  in status_update_cb() and the one beside the Invert button to remove
//  it.
//  See test/diversity/devtools/README.md.
// ===================================================================
//
// Records the analysis blocks to a file so a real signal can be replayed
// through the engine offline. Where the file goes, how long it runs and
// what note is stored with it come from the environment
// (PIHPSDR_DIVCAP_DIR / _SECONDS / _NOTE) rather than from properties,
// so nothing about it survives in an operator's config.
//
static GtkWidget *divcap_b = NULL;

//
// Declared here rather than in diversity_auto.h: nfft is private to
// diversity_auto.c, so the arming call has to live there, but the header
// is a permanent file and this is not.
//
extern int diversity_auto_capture_start(void);
extern void diversity_auto_capture_stop(void);

static void divcap_cb(GtkWidget *widget, gpointer data) {
  (void)data;

  if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(widget))) {
    //
    // Switch diversity on first if it is off, so the capture starts cold
    // and records acquisition and settling - arming the recorder and then
    // reaching for the Diversity tick means every capture starts already
    // converged.
    //
    const int started_here = !diversity_enabled;

    if (started_here) { radio_set_diversity(1); }

    if (!diversity_auto_capture_start()) {
      //
      // No analysis thread running - the objective is Manual, so there is
      // nothing to record - or the file would not open. Come back out, and
      // leave the radio as it was found.
      //
      if (started_here) { radio_set_diversity(0); }

      gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(widget), FALSE);
    }
  } else {
    diversity_auto_capture_stop();
  }
}
#endif

static void cleanup(void) {
  if (status_timer != 0) {
    g_source_remove(status_timer);
    status_timer = 0;
  }

  if (dialog != NULL) {
    GtkWidget *tmp = dialog;
    dialog = NULL;
    //
    // Hold is deliberately left as it is. A held weight is a valid way to
    // keep a local noise source nulled, or to keep a peak that favours one
    // direction, so it stays in force until the operator releases it or
    // diversity is switched off and on again (see radio_set_diversity()).
    //
    hold_b = NULL;
    enable_b = NULL;
#ifdef DIVERSITY_CAPTURE
    level_b = NULL;
#endif
    split_combo = NULL;
    balance_scale = NULL;
    agc_link_check = NULL;
    if (att_cal_timer != 0) {
      g_source_remove(att_cal_timer);
      att_cal_timer = 0;
      diversity_auto_measure_stop();
    }
    att_scale[0] = att_scale[1] = NULL;
    att_cal_status = NULL;
    //
    // A WAV recording ends with the dialog, by request. (A capture does
    // not: see below.)
    //
#ifdef DIVERSITY_CAPTURE
    ear_record_stop(EAR_REC_WAV);
    wav_b = NULL;
#endif
    gtk_widget_destroy(tmp);
    // devel/wdsp220 (LC-083): a window of its own, not sub_menu, so that
    // it stays open beside the WDSP Null dialog; sub_menu and active_menu
    // belong to whatever menu is open.
    win_centre_btn = NULL;
    win_width_btn = NULL;
    coh_scale = NULL;
    tau_scale = NULL;
    ref_combo = NULL;
    radio_save_state();
#ifdef DIVERSITY_CAPTURE
    //
    // DEVELOPMENT TOOL. The capture carries on - closing the menu is not a
    // reason to stop recording, and it stops itself at its budget. Only the
    // widget goes.
    //
    divcap_b = NULL;
#endif
  }
}

static gboolean close_cb(void) {
  cleanup();
  return TRUE;
}

static void sanitize_man_values() {
  //
  // set coarse/fine values from "sanitized" actual values
  //
  if (div_gain >  27.0) { div_gain = 27.0; }
  if (div_gain < -27.0) { div_gain = -27.0; }
  while (div_phase >  180.0) { div_phase -= 360.0; }
  while (div_phase < -180.0) { div_phase += 360.0; }
  gain_coarse = 2.0 * round(0.5 * div_gain);
  if (div_gain >  25.0) { gain_coarse = 25.0; }
  if (div_gain < -25.0) { gain_coarse = -25.0; }
  gain_fine = div_gain - gain_coarse;
  phase_coarse = 4.0 * round(div_phase * 0.25);
  phase_fine = div_phase - phase_coarse;
}

//
// The ear split needs the combiner running to have two arms to split, and
// it stands down while RX2 has a panel of its own (see div_split_set()).
// It is local to the radio for now: the remote audio path carries one mono
// sample per receiver. div_split keeps whatever the operator chose while
// the combo is greyed, so it comes back with Div. Balance is worth setting
// whenever a split is chosen, running or not.
//
static void div_split_sensitive(void) {
  if (split_combo != NULL) {
    int ok = !radio_is_remote && diversity_enabled && receivers < 2;
#ifdef RADE_NATIVE
    if (rade_native_waveform() != 0) { ok = 0; }          // RADE takes precedence: the split is off while it is on
#endif
    gtk_widget_set_sensitive(split_combo, ok);
  }

  if (balance_scale != NULL) {
    gtk_widget_set_sensitive(balance_scale, !radio_is_remote && div_split != DIV_SPLIT_OFF);
  }

  if (agc_link_check != NULL) {
    gtk_widget_set_sensitive(agc_link_check, !radio_is_remote && div_split != DIV_SPLIT_OFF);
  }
}

static void split_cb(GtkWidget *widget, gpointer data) {
  div_split_set(gtk_combo_box_get_active(GTK_COMBO_BOX(widget)));
  div_split_sensitive();
  if (gtk_combo_box_get_active(GTK_COMBO_BOX(widget)) != div_split) {    // div_split_set() refused it (RADE is on)
    gtk_combo_box_set_active(GTK_COMBO_BOX(widget), div_split);
  }
}

static void agc_link_cb(GtkWidget *widget, gpointer data) {
  radio_set_agc_link(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(widget)));
}

static void balance_cb(GtkWidget *widget, gpointer data) {
  div_split_balance = gtk_range_get_value(GTK_RANGE(widget));
  radio_calc_split_balance();
}

#ifdef DIVERSITY_CAPTURE
//
// DEVELOPMENT TOOL. WAV: record RX1's audio output before the AF gain,
// both channels, to ./wav/, with the per-block CSV beside it. The name says
// when, where, in what mode, and what was being presented - so a folder of
// them can be read without opening any. See ear_record.h.
//
static void wav_name(char *buf, size_t len) {
  const char *pres;

  if (!diversity_enabled) {
    pres = "rx1";
  } else if (div_split_active()) {
    pres = (div_split == DIV_SPLIT_RAW) ? "div-per-ear" : "div-sum-diff";
  } else {
    //
    // By name, not by number: the numbers are upstream's to change (TEST
    // 770d2824 moved Sum, Null and Best to make room for WDSP modes).
    //
    switch (div_auto_mode) {
    case DIV_MANUAL:
      pres = "div-manual";
      break;

    case DIV_AUTO_SUM:
      pres = "div-sum";
      break;

    case DIV_AUTO_NULL:
      pres = "div-null";
      break;

    case DIV_AUTO_BEST:
      pres = "div-best";
      break;

    default:
      pres = "div";
      break;
    }
  }

  const long long f = vfo[0].ctun ? vfo[0].ctun_frequency : vfo[0].frequency;
  const int m = vfo[0].mode;
  time_t now = time(NULL);
  struct tm tm;
  char stamp[32];
  localtime_r(&now, &tm);
  strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tm);
  snprintf(buf, len, "wav/%s_%.3fkHz_%s_%s.wav", stamp, (double)f / 1000.0,
           (m >= 0 && m < MODES) ? mode_string[m] : "mode", pres);
}

static void wav_cb(GtkWidget *widget, gpointer data) {
  (void)data;

  if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(widget))) {
    char path[256], csvp[256];
    wav_name(path, sizeof(path));
    snprintf(csvp, sizeof(csvp), "%.*s.csv", (int)strlen(path) - 4, path);

    if (g_mkdir_with_parents("wav", 0755) != 0 ||
        !ear_record_start(path, csvp, EAR_REC_WAV)) {
      //
      // The folder or file would not open, or a capture is already
      // recording the ears. Come back out.
      //
      gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(widget), FALSE);
    }
  } else {
    ear_record_stop(EAR_REC_WAV);
    gtk_button_set_label(GTK_BUTTON(widget), "WAV");
  }
}
#endif

static void enable_cb(GtkWidget *widget, gpointer data) {
  int state = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(widget));
  //
  // This starts or stops the analysis thread.
  //
  radio_set_diversity(state);
  div_split_sensitive();
}

static void att_cb(GtkWidget *widget, gpointer data) {
  int val = my_range_get_value_as_int(GTK_RANGE(widget));
  suppress_popup_sliders++;
  radio_set_adc_attenuation(GPOINTER_TO_INT(data), val);
  suppress_popup_sliders--;
}

//
// Balance the arms' noise floors by attenuating the hotter one. Runs when
// the button is pressed, once, and never again by itself.
//
// The floor is div_nf0/div_nf1 from the engine: the band noise outside the
// RX filter, per arm, as an absolute level, so the ratio of the two is the
// difference between the arms with the attenuators as they stand. While the
// band noise is above the converter's own, a dB of attenuation takes a dB
// off that arm's floor, so the hotter arm needs its excess in attenuation.
// Only the floor is used: the overload flag trips on impulse noise that does
// not touch reception, and is not consulted.
//
// Arm 0 is RX0's ADC (ADC2 when RX1 is on it).
//
// Step 1 reads the floors and sets the attenuation. Step 2, a few seconds
// later, reads them again (an attenuator change restarts them) and reports
// what is left. It runs on the GTK thread by timeout and never waits.
//
#define ATT_CAL_SETTLE_MS 5000

static void att_cal_say(const char *fmt, ...) {
  if (att_cal_status == NULL) { return; }
  char buf[160];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  gtk_label_set_text(GTK_LABEL(att_cal_status), buf);
}

static gboolean att_cal_check(gpointer data) {
  att_cal_timer = 0;
  double n0, n1;
  int ok = diversity_auto_noise_floor(&n0, &n1);
  diversity_auto_measure_stop();                       // the run ends here, whatever happens
  if (isTransmitting) {
    att_cal_say("Stopped: transmitting.");
    return FALSE;
  }
  if (!ok || !(n0 > 0.0) || !(n1 > 0.0)) {
    att_cal_say("Set. No floor to check it against yet.");
    return FALSE;
  }
  const double d = 10.0 * log10(n0 / n1);
  att_cal_say("Done. Arm 0 is %+.1f dB from arm 1 (ADC1 %d dB, ADC2 %d dB).",
              d, adc[0].attenuation, adc[1].attenuation);
  return FALSE;
}

//
// Stage 2, after the wait: the floors have been measured fresh for the
// last few seconds, whichever reference is running. See att_cal_cb().
//
static gboolean att_cal_apply(gpointer data) {
  double n0, n1;
  att_cal_timer = 0;
  if (isTransmitting) {
    diversity_auto_measure_stop();
    att_cal_say("Stopped: transmitting.");
    return FALSE;
  }
  if (!diversity_enabled) {
    diversity_auto_measure_stop();
    att_cal_say("Diversity is off: there is no floor to measure.");
    return FALSE;
  }
  if (!diversity_auto_noise_floor(&n0, &n1) || !(n0 > 0.0) || !(n1 > 0.0)) {
    diversity_auto_measure_stop();
    att_cal_say("No noise floor. Needs a clear spot outside the filter, with diversity running.");
    return FALSE;
  }
  const double d = 10.0 * log10(n0 / n1);              // + : arm 0 is hotter
  const int hot_arm = (d > 0.0) ? 0 : 1;
  const int hot_adc = (hot_arm == 0) ? receiver[0]->adc : 1 - receiver[0]->adc;
  const int excess = (int)lround(fabs(d));
  if (excess < 1) {
    diversity_auto_measure_stop();
    att_cal_say("Already balanced: arms within %.1f dB.", fabs(d));
    return FALSE;
  }
  const int old_att = adc[hot_adc].attenuation;
  int new_att = old_att + excess;
  const int capped = (new_att > 31);
  if (capped) { new_att = 31; }
  if (new_att == old_att) {
    diversity_auto_measure_stop();
    att_cal_say("ADC%d is %.1f dB hotter but is already at 31 dB.", hot_adc + 1, fabs(d));
    return FALSE;
  }
  radio_set_adc_attenuation(hot_adc, new_att);
  if (att_scale[hot_adc] != NULL) {
    gtk_range_set_value(GTK_RANGE(att_scale[hot_adc]), adc[hot_adc].attenuation);
  }
  att_cal_say("ADC%d was %.1f dB hotter: %d -> %d dB%s. Checking...", hot_adc + 1, fabs(d),
              old_att, new_att, capped ? " (limit)" : "");
  att_cal_timer = g_timeout_add(ATT_CAL_SETTLE_MS, att_cal_check, NULL);
  return FALSE;
}

#define ATT_CAL_MEASURE_S 4.0

static void att_cal_cb(GtkWidget *widget, gpointer data) {
  if (att_cal_timer != 0) { return; }                  // one run at a time
  if (isTransmitting) {
    att_cal_say("Not while transmitting.");
    return;
  }
  if (!diversity_enabled) {
    att_cal_say("Diversity is off: there is no floor to measure.");
    return;
  }
  //
  // RADE V1 does not transform, so has no floor of its own: it makes one
  // for this window only. The other references keep theirs current and
  // simply have it settle. Either way the reading is a few seconds old.
  //
  // In Manual nothing is measuring the floor: run the analysis thread for
  // this measurement (and the check after it), and stop it at the end.
  //
  diversity_auto_measure_start();
  diversity_auto_noise_floor_demand(ATT_CAL_MEASURE_S);
  att_cal_say("Measuring the noise floor...");
  att_cal_timer = g_timeout_add((guint)(1000.0 * (ATT_CAL_MEASURE_S + 0.5)), att_cal_apply, NULL);
}

static void gain_coarse_changed_cb(GtkWidget *widget, gpointer data) {
  gain_coarse = gtk_range_get_value(GTK_RANGE(widget));
  div_gain = gain_coarse + gain_fine;
  if (radio_is_remote) {
    send_diversity(cl_sock_tcp, diversity_enabled, div_gain, div_phase);
    return;
  }
  rx_set_div_ngp(1.0, div_gain, div_phase);
}

static void gain_fine_changed_cb(GtkWidget *widget, gpointer data) {
  gain_fine = gtk_range_get_value(GTK_RANGE(widget));
  div_gain = gain_coarse + gain_fine;
  if (radio_is_remote) {
    send_diversity(cl_sock_tcp, diversity_enabled, div_gain, div_phase);
    return;
  }
  rx_set_div_ngp(1.0, div_gain, div_phase);
}

static void phase_coarse_changed_cb(GtkWidget *widget, gpointer data) {
  phase_coarse = gtk_range_get_value(GTK_RANGE(widget));
  div_phase = phase_coarse + phase_fine;
  if (radio_is_remote) {
    send_diversity(cl_sock_tcp, diversity_enabled, div_gain, div_phase);
    return;
  }
  rx_set_div_ngp(1.0, div_gain, div_phase);
}

static void phase_fine_changed_cb(GtkWidget *widget, gpointer data) {
  phase_fine = gtk_range_get_value(GTK_RANGE(widget));
  div_phase = phase_coarse + phase_fine;
  if (radio_is_remote) {
    send_diversity(cl_sock_tcp, diversity_enabled, div_gain, div_phase);
    return;
  }
  rx_set_div_ngp(1.0, div_gain, div_phase);
}


//
// Which sideband the RADE modem is on, as the operator set it. Shown
// because it is the one thing about this mode they can get wrong: with
// the passband on the wrong sideband the correlator is looking at the
// mirror image of the signal and will never lock.
//
// Internally this is "the modem is below/above the carrier"; LSB and USB
// is what an operator reads.
//
static const char *div_rade_side_text(void) {
  return (div_rade_side_get() < 0) ? "LSB" : "USB";
}

//
// The status line.
//
// Five columns, each its own label with a minimum width, side by side:
// what is being measured, what the loop is doing, the coherence the gate
// is comparing with Min coherence (blank on RADE V1, which has none), one
// detail belonging to the mode, and the weight. A column is as wide as the
// widest thing it can show, so a state going from "track" to "wait" cannot
// move the coherence beside it, and the whole line stays about as wide as
// it was as a single label. They are in the dialog's own font, like every
// other label in it; the font size is fixed at 15 px by css.c, so the
// widths are in pixels.
//
// The widths, in pixels, with a few to spare each:
//   tag     "Win 24Hz*"
//   state   "search"
//   coh     "coh 100%"
//   detail  "+1234.5 Hz"
//
#define DIV_STATUS_W_TAG     88
#define DIV_STATUS_W_STATE   60
#define DIV_STATUS_W_COH     80
#define DIV_STATUS_W_DETAIL  98

enum { DIV_COL_TAG, DIV_COL_STATE, DIV_COL_COH, DIV_COL_DETAIL, DIV_COL_WEIGHT, DIV_COLS };
static GtkWidget *status_col[DIV_COLS];
static const int status_w[DIV_COLS] = {
  DIV_STATUS_W_TAG, DIV_STATUS_W_STATE, DIV_STATUS_W_COH, DIV_STATUS_W_DETAIL, -1
};

//
// A status label: the dialog's usual one, left-justified, with a minimum
// width in pixels (-1 for none).
//
static GtkWidget *div_status_label(int width_px) {
  GtkWidget *l = gtk_label_new("");
  gtk_widget_set_name(l, "boldlabel");
  gtk_label_set_xalign(GTK_LABEL(l), 0.0);
  gtk_widget_set_size_request(l, width_px, -1);
  return l;
}

static void div_status_set(const char *tag, const char *state, const char *coh,
                           const char *detail, double g, double p) {
  char wt[48];
  snprintf(wt, sizeof(wt), "%+5.1f dB %+4.0f°", g, p);
  gtk_label_set_text(GTK_LABEL(status_col[DIV_COL_TAG]), tag);
  gtk_label_set_text(GTK_LABEL(status_col[DIV_COL_STATE]), state);
  gtk_label_set_text(GTK_LABEL(status_col[DIV_COL_COH]), coh);
  gtk_label_set_text(GTK_LABEL(status_col[DIV_COL_DETAIL]), detail);
  gtk_label_set_text(GTK_LABEL(status_col[DIV_COL_WEIGHT]), wt);
}

//
// Reflect what the analysis thread is doing. It only ever writes plain
// scalars, so the GUI polls them here rather than having a worker thread
// touch widgets.
//
//
// The second status line: which antenna is measuring better, and which
// one the selection objective is using.
//
// Worth its own line in every mode, not just in Best. An antenna that
// reads 12 dB down because it is deaf and one that reads 12 dB down
// because it is quiet look identical on the panadapter and want opposite
// weights - which is the case the 60 m captures turned up. See Finding 13
// in docs/diversity-measurements.md.
//
// From the same left edge as the line above it.
//
static void div_arm_status_set(void) {
  char text[96];

  if (arm_label == NULL) { return; }

  if (!div_auto_running || !div_auto_arm_valid) {
    snprintf(text, sizeof(text), "Antennas  measuring");
  } else {
    double d = fabs(div_auto_arm_db);
    char sel[20];
    sel[0] = 0;

    if (d > 99.9) { d = 99.9; }

    //
    // Named as the hardware and the attenuator row name them, ADC1 and
    // ADC2, and by converter rather than by arm: arm 0 is the ADC RX1 is
    // set to, so with RX1 on ADC2 arm 0 is ADC2.
    //
    const int rxadc = receiver[0]->adc;

    if (div_auto_mode == DIV_AUTO_BEST) {
      snprintf(sel, sizeof(sel), "  using ADC%d", (div_auto_arm_pick ^ rxadc) + 1);
    }

    snprintf(text, sizeof(text), "Antennas  ADC%d better by %4.1f dB%s",
             (((div_auto_arm_db > 0.0) ? 1 : 0) ^ rxadc) + 1, d, sel);
  }

  gtk_label_set_text(GTK_LABEL(arm_label), text);
}

//
// Keep the bottom of the Min coherence slider on the gate's noise floor.
//
// The floor moves with the reference, the window (or the RX filter it
// follows), the occupied span on FSK/Digital, the bin width and the
// averaging time - see diversity_auto_coh_floor(). Following it here, on
// the status tick, catches every one of those however it changed,
// including from outside the menu.
//
// The setting itself is not touched. The slider shows the larger of the
// setting and the floor, which is what the gate compares against, and
// when the floor comes down again the operator's own value reappears.
// coh_cb() is blocked while the slider is moved, so the floor is not
// taken for an operator setting and filed as one.
//
static void coh_cb(GtkWidget *widget, gpointer data);

static void div_coh_range_update(void) {
  if (coh_scale == NULL) { return; }

  const double lo = 100.0 * diversity_auto_coh_floor(div_auto_ref);
  GtkAdjustment *adj = gtk_range_get_adjustment(GTK_RANGE(coh_scale));
  const double want = fmax(100.0 * div_auto_coherence_min, lo);

  if (fabs(gtk_adjustment_get_lower(adj) - lo) < 0.05
      && fabs(gtk_range_get_value(GTK_RANGE(coh_scale)) - want) < 0.05) { return; }

  g_signal_handlers_block_by_func(coh_scale, coh_cb, NULL);
  gtk_range_set_range(GTK_RANGE(coh_scale), lo, 95.0);
  gtk_range_set_value(GTK_RANGE(coh_scale), want);
  g_signal_handlers_unblock_by_func(coh_scale, coh_cb, NULL);
}

//
// The tracked carrier or CW tone, for the status line, measured from the
// zero beat - so a correctly tuned signal reads near zero in every mode.
// That is the shifted frame's own zero everywhere but CW. There
// rx_set_filter() folds the sidetone into the passband, so
// div_auto_carrier - in the same frame as filter_low and filter_high - sits
// one pitch away from the note being listened to, and the readout showed
// about +800 Hz for a signal tuned exactly right. div_window_zero() takes
// it back out, the same correction the panadapter's carrier line and the
// hand-placed window use.
//
// One decimal, and none at all past 10 kHz: the field is ten characters
// and "+400000 Hz" is exactly that.
//
static void div_tone_detail(char *detail, size_t len) {
  const double f = div_auto_carrier - div_window_zero(vfo[0].mode, cw_keyer_sidetone_frequency);
  snprintf(detail, len, (fabs(f) < 10000.0) ? "%+.1f Hz" : "%+.0f Hz", f);
}

static int status_update_cb(gpointer data) {
  if (dialog == NULL) {
    status_timer = 0;
    return G_SOURCE_REMOVE;
  }

  div_coh_range_update();
  //
  // Auto's bin width follows Averaging and the reference; this restarts only
  // if it now wants a different transform, which also catches up after a
  // capture (held the transform while it ran).
  //
  diversity_auto_retarget();
#ifdef DIVERSITY_CAPTURE
  div_level_sensitive();
#endif
  //
  // Whether the loop is running is not something this dialog is told
  // about. It changes on the Diversity Enable tick, on a resolution
  // change, and from outside the menu altogether - a toolbar action or a
  // remote client can call radio_set_diversity() while it is open. Every
  // one of those used to need its own call to keep the controls honest,
  // and the Diversity Enable tick did not have one: enabling diversity
  // from inside the dialog started the loop and left Hold and Invert
  // greyed out until something else happened to refresh them.
  //
  // Doing it on the tick instead makes that class of bug impossible.
  // gtk_widget_set_sensitive() returns immediately when the state is
  // unchanged, so this is six comparisons four times a second.
  //
  //
  // Track the automatically determined values in the manual sliders so
  // the operator can see where the loop has settled, and so the sliders
  // start from there if auto is switched off.
  //
  // Not under Hold: the sliders belong to the operator then, and moving
  // them underneath would make the control useless.
  //

#ifdef DIVERSITY_CAPTURE

  if (wav_b != NULL && ear_record_owner() == EAR_REC_WAV) {
    char t[32], lbl[48];
    ear_record_status(t, sizeof(t));
    snprintf(lbl, sizeof(lbl), "WAV %s", t);
    gtk_button_set_label(GTK_BUTTON(wav_b), lbl);
  }

  //
  // DEVELOPMENT TOOL. The block count goes on the button rather than into
  // the status line.
  //
  if (divcap_b != NULL) {
    char cap[48];
    diversity_capture_status(cap, sizeof(cap));
    gtk_button_set_label(GTK_BUTTON(divcap_b), (cap[0] != '\0') ? cap : "Capture");

    if (!div_capture_active && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(divcap_b))) {
      //
      // It reached its block budget and closed itself. Follow it out.
      //
      gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(divcap_b), FALSE);
    }
  }

#endif
  div_arm_status_set();

  //
  // Hold can be released from outside this dialog - switching diversity
  // off, or a remote client - so keep the button in step with it.
  //
  if (hold_b && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(hold_b)) != div_auto_hold) {
    g_signal_handlers_block_by_func(hold_b, G_CALLBACK(hold_cb), NULL);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(hold_b), div_auto_hold);
    g_signal_handlers_unblock_by_func(hold_b, G_CALLBACK(hold_cb), NULL);
  }

  //
  // The same for Enable: diversity is also switched by the DIVT action (a
  // CAT command, a toolbar button) and by a remote client, none of which
  // knows about this dialog. Blocking the handler keeps this from calling
  // radio_set_diversity() again.
  //
  if (enable_b && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(enable_b)) != diversity_enabled) {
    g_signal_handlers_block_by_func(enable_b, G_CALLBACK(enable_cb), NULL);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(enable_b), diversity_enabled);
    g_signal_handlers_unblock_by_func(enable_b, G_CALLBACK(enable_cb), NULL);
  }

  if (!div_auto_running) {
    div_status_set("Auto off", "", "", "", div_gain, div_phase);
    return G_SOURCE_CONTINUE;
  }

  char tag[32], detail[32], coh[16];
  const char *state;
  //
  // Under Hold the weight shown is the one the loop has tracked to, not
  // the one being applied - seeing the two apart is the point of it. The
  // sliders show what is applied.
  //
  const double g = div_auto_hold ? div_track_gain  : div_gain;
  const double p = div_auto_hold ? div_track_phase : div_phase;
  //
  // "*" on the tag: the window ran past the Nyquist limit for this sample
  // rate and was clamped, so it is not the one that was asked for.
  //
  const char *clamp = div_auto_clamped ? "*" : "";
  detail[0] = 0;
  //
  // The coherence the gate compares with Min coherence, on every reference
  // that has that setting. RADE has none (the pilot, or for V2 the cyclic
  // prefix, gates), so its field stays blank.
  //
  if (DIV_REF_IS_RADE(div_auto_ref)) {
    coh[0] = 0;
  } else {
    snprintf(coh, sizeof(coh), "coh %3.0f%%", 100.0 * div_auto_coherence);
  }

  switch (div_auto_ref) {
  case DIV_REF_CARRIER:
    snprintf(tag, sizeof(tag), "Car %.0fHz%s", div_auto_binhz, clamp);

    if (!div_auto_carrier_valid) {
      state = "search";
    } else {
      state = div_auto_hold ? "HOLD" : (div_auto_holding ? "wait" : "track");
      div_tone_detail(detail, sizeof(detail));
    }

    break;

  case DIV_REF_RADE_V1:
  case DIV_REF_RADE_V2:
    snprintf(tag, sizeof(tag), "RADE V%d", div_auto_ref == DIV_REF_RADE_V2 ? 2 : 1);

    if (rade_corr_locked) {
      //
      // The pilot percentage is the share of the energy in the pilot span
      // that the pilot itself accounts for, so it reads low under strong
      // QRM even while the correlator tracks perfectly well - which is
      // the situation this mode exists for. Lock is the thing to watch.
      //
      //
      // "fade": locked, but the pilot is not currently strong enough to
      // measure from, so the weight is frozen at its last good value.
      // That is a fade, not a loss - the lock is kept until a new one
      // replaces it, and meanwhile the correlator searches for one.
      //
      state = div_auto_hold ? "HOLD" : (div_auto_holding ? "fade" : "LOCK");
      snprintf(detail, sizeof(detail), "%s %3.0f%%",
               div_rade_side_text(), 100.0 * rade_corr_quality);
    } else {
      state = rade_corr_confirming ? "confrm" : "search";
      snprintf(detail, sizeof(detail), "%s", div_rade_side_text());
    }

    break;

  case DIV_REF_CW:
    snprintf(tag, sizeof(tag), "CW %.0fHz%s", div_auto_binhz, clamp);

    if (!div_auto_carrier_valid) {
      state = div_auto_hold ? "HOLD" : "search";
    } else {
      //
      // The tone being tracked: the same readout as the carrier tracker,
      // and the shaded span on the panadapter.
      //
      state = div_auto_hold ? "HOLD" : (div_auto_holding ? "wait" : "track");
      div_tone_detail(detail, sizeof(detail));
    }

    break;

  case DIV_REF_DIGITAL_IQ:
    snprintf(tag, sizeof(tag), "Dig %.0fHz%s", div_auto_binhz, clamp);

    if (!div_auto_occ_valid) {
      //
      // Nothing in the region stands above its own noise floor. This is
      // the ordinary no-signal state, not a fault, and it is the one
      // worth distinguishing: it says the region is in the right place
      // but empty, where "wait" would say something was found and then
      // rejected for incoherence.
      //
      state = div_auto_hold ? "HOLD" : "search";
      snprintf(detail, sizeof(detail), "no signal");
    } else {
      state = div_auto_hold ? "HOLD" : (div_auto_holding ? "wait" : "track");
      //
      // The occupied width: it is what the occupancy split decided, and it
      // is checkable against the darker band on the panadapter.
      //
      snprintf(detail, sizeof(detail), "occ %4.0fHz",
               div_auto_occ_hi - div_auto_occ_lo);
    }

    break;

  default:
    snprintf(tag, sizeof(tag), "Win %.0fHz%s", div_auto_binhz, clamp);
    state = div_auto_hold ? "HOLD" : (div_auto_holding ? "wait" : "track");
    break;
  }

  div_status_set(tag, state, coh, detail, g, p);
  return G_SOURCE_CONTINUE;
}

//
// The labels of the "Measure on" combo, indexed by DIV_REF_*.
//
static const char *const div_ref_labels[] = {
  [DIV_REF_BAND]       = "Window (wideband)",
  [DIV_REF_CW]         = "CW / Morse (keyed tone)",
  [DIV_REF_DIGITAL_IQ] = "FSK/Digital (occupancy MVDR)",
  [DIV_REF_CARRIER]    = "Carrier (AM/SAM)",
  [DIV_REF_RADE_V1]    = "RADE V1 pilot (MVDR)",
  [DIV_REF_RADE_V2]    = "RADE V2 prefix (blind)"
};

#define DIV_REF_NROWS ((int)(sizeof(div_ref_labels) / sizeof(div_ref_labels[0])))

//
// devtest/everything: the "Mode" rows and the mode numbers. Upstream TEST
// 770d2824 put DIV_WDSP_FLOOR and DIV_WDSP_NNR at 1 and 2 (no row yet), so
// Sum, Null and Best are 3, 4 and 5 while the rows stay Manual, Sum, Null,
// Best. The rows are mapped by name, never used as the mode. The "WDSP"
// row (upstream's DIV_WDSP_FLOOR slot) hands the antennas to WDSP 2.20's
// estimator and shows its panel; our engine applies nothing there.
//
static const int div_mode_rows[] = { DIV_MANUAL, DIV_AUTO_SUM, DIV_AUTO_NULL, DIV_WDSP, DIV_AUTO_BEST };

//
// One panel per mode: Manual's sliders, our engine's controls, or WDSP's.
//
static void show_mode_panel(void) {
  gtk_widget_set_visible(mcontainer, div_auto_mode == DIV_MANUAL);
  gtk_widget_set_visible(acontainer, div_mode_is_engine(div_auto_mode));
  gtk_widget_set_visible(wcontainer, div_auto_mode == DIV_WDSP);
}
#define DIV_MODE_NROWS ((int)(sizeof(div_mode_rows) / sizeof(div_mode_rows[0])))

static int div_mode_of_row(int row) {
  return (row >= 0 && row < DIV_MODE_NROWS) ? div_mode_rows[row] : DIV_MANUAL;
}

static int div_row_of_mode(int mode) {
  for (int r = 0; r < DIV_MODE_NROWS; r++) {
    if (div_mode_rows[r] == mode) { return r; }
  }

  return -1;   // a mode with no row (upstream's WDSP placeholders): none shown
}

static void mode_changed_cb(GtkWidget *widget, gpointer data) {
  int previous = div_auto_mode;
  div_auto_mode = div_mode_of_row(gtk_combo_box_get_active(GTK_COMBO_BOX(widget)));

  if (div_auto_mode == DIV_MANUAL) {
    //
    // Copy the "auto" parameters to "manual". To do so, re-calculate
    // the coarse/fine value and change the GUI elements, which then
    // will fire the callbacks
    //
    sanitize_man_values();
    gtk_range_set_value(GTK_RANGE(gain_coarse_scale), gain_coarse);
    gtk_range_set_value(GTK_RANGE(gain_fine_scale), gain_fine);
    gtk_range_set_value(GTK_RANGE(phase_coarse_scale), phase_coarse);
    gtk_range_set_value(GTK_RANGE(phase_fine_scale), phase_fine);
  }

  show_mode_panel();
  gtk_window_resize(GTK_WINDOW(dialog), 1, 1);

  //
  // Null and Sum are two formulas over the same accumulated cross and
  // auto spectra - only the sign and which power normalises it differ, so
  // the answers are 180 degrees apart. Nothing about the analysis depends
  // on which is selected.
  //
  // So do not restart the engine here. Restarting resets those
  // accumulators, and with a long averaging time both objectives then
  // spent seconds re-converging from nothing, which made switching
  // between them look like it did nothing at all.
  //
  // Only whether the analysis thread exists depends on this control.
  //
  //
  // devtest/everything: our engine runs only in Sum, Null and Best, and
  // WDSP Null only in WDSP; diversity_auto_restart() sets both, so either
  // can run, never both.
  //
  if (div_mode_is_engine(previous) != div_mode_is_engine(div_auto_mode) ||
      previous == DIV_WDSP || div_auto_mode == DIV_WDSP) {
    diversity_auto_restart();
  } else if ((previous == DIV_AUTO_NULL && div_auto_mode == DIV_AUTO_SUM) ||
             (previous == DIV_AUTO_SUM && div_auto_mode == DIV_AUTO_NULL)) {
    //
    // Null <-> Sum. Turn the weight in force through 180 degrees now, as
    // well as changing which answer the loop computes: the two objectives
    // are that far apart, and waiting for the loop to get there does not
    // work when it is not applying anything - see diversity_auto_invert().
    //
    // This is the same path the Invert button takes, deliberately, so the
    // button and the combo cannot behave differently.
    //
    // On a client both calls are refused and the radio does this instead,
    // drawing the same conclusion from the settings block below. The
    // inverted weight arrives with the next status push.
    //
    diversity_auto_invert();
  }

  div_send_settings(DIV_ACTION_NONE);
}

//
// Null and Sum are the same measurement with the sign of the answer and
// the power that normalises it exchanged, so they are 180 degrees apart.
// Swapping between them is the quickest way to tell whether the array is
// pointed at the wanted signal or at the interference, which is worth a
// button of its own rather than a trip through the combo.
//
// It does nothing but move the combo: everything else - turning the
// weight in force through 180 degrees, telling the loop not to slew, and
// putting the new value in the sliders - happens in mode_changed_cb(), so
// there is exactly one description of what changing the objective does.
//
// Null and Sum are the whole of it. Best has no opposite - it selects an
// antenna rather than steering a null - and mode_changed_cb() has no
// inversion to perform for a Best -> Null move, so the button would
// change objective and nothing else. update_manual_sensitivity() greys it
// out there; this is the belt to that pair of braces.
//
// cppcheck-suppress constParameterCallback
static void invert_cb(GtkWidget *widget, gpointer data) {
  if (div_auto_mode != DIV_AUTO_SUM && div_auto_mode != DIV_AUTO_NULL) { return; }

  //
  // This sends a signal, so mode_changed_cb does the rest
  //
  gtk_combo_box_set_active(GTK_COMBO_BOX(auto_btn),
                           div_row_of_mode((div_auto_mode == DIV_AUTO_NULL) ? DIV_AUTO_SUM : DIV_AUTO_NULL));
}

// cppcheck-suppress constParameterCallback
static void hold_cb(GtkWidget *widget, gpointer data) {
  diversity_auto_set_hold(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(widget)));
  div_send_settings(DIV_ACTION_NONE);
}

//
// Some parameters of the engine are stored individually "by the reference"
// So when changing the reference, one has to store the old parameters in
// their individual slot, and restore them from the new slot.
//
static void store_ref_values(int ref) {
  switch (ref) {
  case DIV_REF_CARRIER:
    div_carrier_centre = div_auto_centre;
    div_carrier_width  = div_auto_width;
    div_carrier_cohmin = div_auto_coherence_min;
    break;
  case DIV_REF_BAND:
    div_band_centre = div_auto_centre;
    div_band_width  = div_auto_width;
    div_band_cohmin = div_auto_coherence_min;
    break;
  case DIV_REF_DIGITAL_IQ:
    div_digital_centre = div_auto_centre;
    div_digital_width  = div_auto_width;
    div_digital_cohmin = div_auto_coherence_min;
    break;
  case DIV_REF_CW:
    div_cw_centre = div_auto_centre;
    div_cw_width  = div_auto_width;
    div_cw_cohmin = div_auto_coherence_min;
    break;
  case DIV_REF_RADE_V1:
  case DIV_REF_RADE_V2:
    //
    // No window of its own - the correlator decides what it looks at -
    // and no threshold to file any more: its slot is pinned at zero in
    // div_settings_validate(), and storing the live value into it here
    // would let a value that arrived by some other route stick.
    //
    break;
  }
}

static void centre_cb(GtkWidget *widget, gpointer data);
static void width_cb(GtkWidget *widget, gpointer data);
static void coh_cb(GtkWidget *widget, gpointer data);

//
// Show the window and threshold now in force. The handlers are blocked,
// so that this is not taken for the operator moving the controls and
// filed straight back.
//
static void div_ref_widgets_show(void) {
  if (win_centre_btn) {
    g_signal_handlers_block_by_func(win_centre_btn, centre_cb, NULL);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(win_centre_btn), div_auto_centre);
    g_signal_handlers_unblock_by_func(win_centre_btn, centre_cb, NULL);
  }

  if (win_width_btn) {
    g_signal_handlers_block_by_func(win_width_btn, width_cb, NULL);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(win_width_btn), div_auto_width);
    g_signal_handlers_unblock_by_func(win_width_btn, width_cb, NULL);
  }

  if (coh_scale) {
    g_signal_handlers_block_by_func(coh_scale, coh_cb, NULL);
    gtk_range_set_value(GTK_RANGE(coh_scale), 100.0 * div_auto_coherence_min);
    g_signal_handlers_unblock_by_func(coh_scale, coh_cb, NULL);
  }
}

static void restore_ref_values(int ref) {
  //
  // In addition to just restoring the values,
  // GUI elements have to be updated. To this end,
  // block/unblock the respective signals.
  //
  switch (ref) {
  case DIV_REF_CARRIER:
    div_auto_centre = div_carrier_centre;
    div_auto_width = div_carrier_width;
    div_auto_coherence_min = div_carrier_cohmin;
    break;
  case DIV_REF_BAND:
    div_auto_centre = div_band_centre;
    div_auto_width  = div_band_width;
    div_auto_coherence_min = div_band_cohmin;
    break;
  case DIV_REF_DIGITAL_IQ:
    div_auto_centre = div_digital_centre;
    div_auto_width  = div_digital_width;
    div_auto_coherence_min = div_digital_cohmin;
    break;
  case DIV_REF_CW:
    div_auto_centre = div_cw_centre;
    div_auto_width  = div_cw_width;
    div_auto_coherence_min = div_cw_cohmin;
    break;
  case DIV_REF_RADE_V1:
  case DIV_REF_RADE_V2:
    div_auto_coherence_min = 0.0;   // retired - see div_settings_validate()
    break;
  }

  //
  // Without this the controls kept showing the previous reference's
  // window and threshold, and the next move of one of them filed those
  // under the new reference.
  //
  div_ref_widgets_show();
}

static void ref_changed_cb(GtkWidget *widget, gpointer data) {
  //
  // Store the "current values" to the "old ref values",
  // then restore the "current values" from the "new ref values"
  //
  // After restore, modify the GUI elements as to reflect the new values
  //
  store_ref_values(div_auto_ref);
  const int row = gtk_combo_box_get_active(GTK_COMBO_BOX(widget));
  div_auto_ref = (row < 0 || row >= DIV_REF_NROWS) ? DIV_REF_BAND : row;
  restore_ref_values(div_auto_ref);

  //
  // On RADE V1 the wanted signal is the one the pilot correlator is
  // pointing at, so the sensible objective is to maximise its SNR rather
  // than to null the strongest correlated thing in the window. Default to
  // Sum on the way in; the operator can still choose otherwise
  // afterwards.
  //
  if (DIV_REF_IS_RADE(div_auto_ref)) {
    gtk_combo_box_set_active(GTK_COMBO_BOX(auto_btn), div_row_of_mode(DIV_AUTO_SUM));
  }

  //
  // RADE V1 has no threshold of its own any more - the pilot already
  // gates - so its row goes. See div_settings_validate().
  //
  if (coh_label) { gtk_widget_set_visible(coh_label, !DIV_REF_IS_RADE(div_auto_ref)); }

  if (coh_scale) { gtk_widget_set_visible(coh_scale, !DIV_REF_IS_RADE(div_auto_ref)); }

  //
  // Restart if the analysis thread has to come up or go down - which
  // includes the case just above, where selecting a RADE reference moved
  // the objective off Off - or if the pilot correlator's own front end
  // has to be built or torn down.
  //
  diversity_auto_restart();
  diversity_auto_reset();
  div_send_settings(DIV_ACTION_NONE);
}

static void follow_cb(GtkWidget *widget, gpointer data) {
  div_auto_follow_filter = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(widget));

  //
  // Handing the window to the operator: start it on the passband it was
  // following, unless they have already placed one of their own.
  //
  if (!div_auto_follow_filter) {
    double centre, width;

    if (diversity_auto_seed_window(&centre, &width)) {
      div_auto_centre = centre;
      div_auto_width  = width;
    }

    store_ref_values(div_auto_ref);
    div_ref_widgets_show();
  }

  gtk_widget_set_sensitive(win_centre_btn, NOT(div_auto_follow_filter));
  gtk_widget_set_sensitive(win_width_btn, NOT(div_auto_follow_filter));
  diversity_auto_reset();
  div_send_settings(DIV_ACTION_NONE);
}

static void centre_cb(GtkWidget *widget, gpointer data) {
  div_auto_centre = gtk_spin_button_get_value(GTK_SPIN_BUTTON(widget));
  store_ref_values(div_auto_ref);
  diversity_auto_reset();
  div_send_settings(DIV_ACTION_NONE);
}

static void width_cb(GtkWidget *widget, gpointer data) {
  div_auto_width = gtk_spin_button_get_value(GTK_SPIN_BUTTON(widget));
  store_ref_values(div_auto_ref);
  diversity_auto_reset();
  div_send_settings(DIV_ACTION_NONE);
}

//
// The widget's own value is a position, so it has to be told what to
// print. Two decimals below a second, where the steps are 5 ms and the
// operator is choosing between 0.20 and 0.25; one above it, where they
// are not.
//
static gchar *tau_format_cb(GtkScale *scale, gdouble value, gpointer data) {
  (void)scale;
  (void)data;
  const double tau = div_tau_from_pos(value);
  return g_strdup_printf(tau < 1.0 ? "%.3f" : "%.2f", tau);
}

static void tau_cb(GtkWidget *widget, gpointer data) {
  div_auto_tau = div_tau_from_pos(gtk_range_get_value(GTK_RANGE(widget)));
  //
  // Auto's bin width follows Averaging; this restarts only if it moved
  // the transform length.
  //
  diversity_auto_retarget();
  div_send_settings(DIV_ACTION_NONE);
}

static void coh_cb(GtkWidget *widget, gpointer data) {
  (void)data;

  //
  // restore_ref_values() moves this slider when the reference changes,
  // and div_coh_range_update() moves it on the status tick, each with
  // this handler blocked: neither is the operator setting a value, and the
  // slider's half-percent step would quantise the value on the way back in.
  //
  div_auto_coherence_min = 0.01 * gtk_range_get_value(GTK_RANGE(widget));
  store_ref_values(div_auto_ref);
  //
  // Straight into the selected reference's own slot as well, so that a
  // settings block sent from here carries the new value rather than
  // whatever was stored at the last reference change.
  //
  div_send_settings(DIV_ACTION_NONE);
}

//
// The engine's nudge on entering or changing a RADE waveform (diversity_auto_rade_waveform_changed()): the reference
// (and, once, the Averaging) is set for the operator, who can change either afterwards. The reference goes the way
// the operator's own choice does - the outgoing reference's window values are filed, the new one's restored - and
// the open menu's combo and slider follow without calling their handlers. Safe with the menu closed.
//
void diversity_menu_nudge(int ref, double tau) {
  if (ref != div_auto_ref) {
    store_ref_values(div_auto_ref);
    div_auto_ref = ref;
    restore_ref_values(div_auto_ref);

    if (ref_combo != NULL) {
      g_signal_handlers_block_by_func(ref_combo, G_CALLBACK(ref_changed_cb), NULL);
      gtk_combo_box_set_active(GTK_COMBO_BOX(ref_combo), div_auto_ref);
      g_signal_handlers_unblock_by_func(ref_combo, G_CALLBACK(ref_changed_cb), NULL);
    }

    diversity_auto_restart();               // the correlator front end is built, or torn down, at start
    diversity_auto_reset();
  }

  if (tau > 0.0) {
    div_auto_tau = tau;

    if (tau_scale != NULL) {
      g_signal_handlers_block_by_func(tau_scale, G_CALLBACK(tau_cb), NULL);
      gtk_range_set_value(GTK_RANGE(tau_scale), div_tau_to_pos(tau));
      g_signal_handlers_unblock_by_func(tau_scale, G_CALLBACK(tau_cb), NULL);
    }

    diversity_auto_retarget();
  }

  div_send_settings(DIV_ACTION_NONE);
}

void diversity_menu(GtkWidget *parent) {
  GtkWidget *btn, *lbl;

  if (dialog != NULL) {
    // devel/wdsp220 (LC-083): already open as a window of its own
    gtk_window_present(GTK_WINDOW(dialog));
    return;
  }

  dialog = gtk_dialog_new();
  gtk_window_set_transient_for(GTK_WINDOW(dialog), GTK_WINDOW(parent));
  GtkWidget *headerbar = gtk_header_bar_new();
  gtk_window_set_titlebar(GTK_WINDOW(dialog), headerbar);
  gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(headerbar), TRUE);
  gtk_header_bar_set_title(GTK_HEADER_BAR(headerbar), "piHPSDR - Diversity");
  g_signal_connect (dialog, "delete_event", G_CALLBACK (close_cb), NULL);
  g_signal_connect (dialog, "destroy", G_CALLBACK (close_cb), NULL);
  GtkWidget *content = gtk_dialog_get_content_area(GTK_DIALOG(dialog));
  GtkWidget *grid = gtk_grid_new();
  gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
  gtk_grid_set_row_homogeneous(GTK_GRID(grid), FALSE);
  gtk_grid_set_column_spacing (GTK_GRID(grid), 5);
  gtk_grid_set_row_spacing (GTK_GRID(grid), 5);
  //
  btn = gtk_button_new_with_label("Close");
  gtk_widget_set_name(btn, "close_button");
  g_signal_connect (btn, "button-press-event", G_CALLBACK(close_cb), NULL);
  gtk_grid_attach(GTK_GRID(grid), btn, 0, 0, 2, 1);
  //
  // First row: basic controls
  //
  int row=1;
  btn = gtk_check_button_new_with_label("Enable");
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (btn), diversity_enabled);
  g_signal_connect(btn, "toggled", G_CALLBACK(enable_cb), NULL);
  gtk_grid_attach(GTK_GRID(grid), btn, 0, row, 2, 1);
  enable_b = btn;
  auto_btn = gtk_combo_box_text_new();
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(auto_btn), "Manual");
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(auto_btn), "Sum (co-phase antennas)");
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(auto_btn), "Null (cancel common signal)");
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(auto_btn), "WDSP (adaptive null)");
  gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(auto_btn), "Best (use the better antenna)");
  gtk_combo_box_set_active(GTK_COMBO_BOX(auto_btn), div_row_of_mode(div_auto_mode));
  gtk_grid_attach(GTK_GRID(grid), auto_btn, 2, row, 4, 1);
  g_signal_connect(auto_btn, "changed", G_CALLBACK(mode_changed_cb), NULL);
#ifdef DIVERSITY_CAPTURE
  level_b = gtk_check_button_new_with_label("Level output");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(level_b), div_auto_normalise);
  gtk_grid_attach(GTK_GRID(grid), level_b, 7, row, 2, 1);
  g_signal_connect(level_b, "toggled", G_CALLBACK(normalise_cb), NULL);
  div_level_sensitive();
#endif
  if (RECEIVERS > 1 && n_adc > 1) {
    //
    // The ears' shared AGC: only means anything where there are two ears,
    // and greyed by div_split_sensitive() when Audio is Summed.
    //
    agc_link_check = gtk_check_button_new_with_label("Link AGC");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(agc_link_check), div_agc_link);
    gtk_widget_set_tooltip_text(agc_link_check,
                                "Both ears take one AGC gain, set by the stronger "
                                "antenna, so the gains move together at every "
                                "instant and the stronger ear does not clip. Off: "
                                "each ear has its own AGC. Applies while a per-ear "
                                "Audio mode is running.");
    gtk_grid_attach(GTK_GRID(grid), agc_link_check, 9, row, 2, 1);
    g_signal_connect(agc_link_check, "toggled", G_CALLBACK(agc_link_cb), NULL);
  }
  //gtk_widget_set_tooltip_text(auto_combo,
  //                          "Sum combines both antennas. Best measures the "
  //                          "signal-to-noise ratio on each and hands the "
  //                          "output to whichever is winning, which is worth "
  //                          "having when one antenna is much better than the "
  //                          "other - and when it is not, Sum is worth about "
  //                          "1.7 dB more. Null is the diagnostic: it cancels "
  //                          "what the two antennas hear in common.");
  if (have_rx_att) {
    row++;
    //
    int rxadc = receiver[0]->adc;
    int otheradc = 1 - rxadc;
    lbl = gtk_label_new("RX1 ATT:");
    gtk_widget_set_name(lbl, "boldlabel");
    gtk_widget_set_halign(lbl, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), lbl, 0, row, 2, 1);
    btn = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 31.0, 1.0);
    gtk_range_set_value(GTK_RANGE(btn), adc[rxadc].attenuation);
    att_scale[rxadc] = btn;
    g_signal_connect(btn, "value_changed", G_CALLBACK(att_cb), GINT_TO_POINTER(rxadc));
    gtk_grid_attach(GTK_GRID(grid), btn, 2, row, 4, 1);
    gtk_widget_add_events(btn, GDK_SCROLL_MASK);
    g_signal_connect(G_OBJECT(btn), "scroll-event", G_CALLBACK(my_scroll_cb), NULL);
    //
    // The other slider belongs to the converter RX1 is not on, so it is
    // ADC2 only while RX1 is on ADC1.
    //
    char otherlbl[16];
    snprintf(otherlbl, sizeof(otherlbl), "ADC%d:", otheradc + 1);
    lbl = gtk_label_new(otherlbl);
    gtk_widget_set_name(lbl, "boldlabel");
    gtk_widget_set_halign(lbl, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), lbl, 6, row, 1, 1);
    btn = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 31.0, 1.0);
    gtk_range_set_value(GTK_RANGE(btn), adc[otheradc].attenuation);
    att_scale[otheradc] = btn;
    g_signal_connect(btn, "value_changed", G_CALLBACK(att_cb), GINT_TO_POINTER(otheradc));
    gtk_widget_add_events(btn, GDK_SCROLL_MASK);
    g_signal_connect(G_OBJECT(btn), "scroll-event", G_CALLBACK(my_scroll_cb), NULL);
    gtk_grid_attach(GTK_GRID(grid), btn, 7, row, 4, 1);
    row++;
    btn = gtk_button_new_with_label("Balance ATT");
    gtk_widget_set_tooltip_text(btn,
                                "One press, once: reads each antenna's noise floor and "
                                "puts the difference on the hotter antenna's attenuator "
                                "so the two floors match. Brings the arms to similar "
                                "levels for the shared AGC and the weight; it is not an "
                                "SNR optimisation. Needs diversity running and a few "
                                "seconds on the frequency first. Uses the noise floor "
                                "only, never the overload flag.");
    gtk_grid_attach(GTK_GRID(grid), btn, 2, row, 2, 1);
    g_signal_connect(btn, "clicked", G_CALLBACK(att_cal_cb), NULL);
    att_cal_status = gtk_label_new("");
    gtk_widget_set_halign(att_cal_status, GTK_ALIGN_START);
    gtk_grid_attach(GTK_GRID(grid), att_cal_status, 4, row, 7, 1);
  }
  if (RECEIVERS > 1 && n_adc > 1) {
    row++;
    //
    // What the two arms are presented as: summed (the normal combiner),
    // or one to each ear. Like Level output it changes what is heard, not
    // what is measured - the analysis sees both raw arms either way.
    //
    lbl = gtk_label_new("Audio:");
    gtk_widget_set_name(lbl, "boldlabel");
    gtk_widget_set_halign(lbl, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), lbl, 0, row, 2, 1);
    split_combo = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(split_combo), "Summed");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(split_combo), "Antenna per ear");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(split_combo), "Sum L / Difference R");
    gtk_combo_box_set_active(GTK_COMBO_BOX(split_combo), div_split);
    gtk_widget_set_tooltip_text(split_combo,
                                "Present the two antennas one to each ear instead of "
                                "summing them. The DDCs are locked together in the "
                                "FPGA, so the ears cannot drift apart.\n\n"
                                "Antenna per ear: the ADC RX1 is set to in the left "
                                "ear, the other ADC in the right.\n\n"
                                "Sum L / Difference R: the combined output in the "
                                "left ear and its inverse (the null) in the right, "
                                "so a signal nulls in one ear while it peaks in the "
                                "other.\n\n"
                                "Uses the second receiver without putting it on "
                                "screen; it follows RX1's mode, filter, AGC and "
                                "noise settings. Not available while RX2 is shown. "
                                "A mono output device mixes the ears back together.");
    gtk_grid_attach(GTK_GRID(grid), split_combo, 2, row, 4, 1);
    g_signal_connect(split_combo, "changed", G_CALLBACK(split_cb), NULL);
    lbl = gtk_label_new("Balance:");
    gtk_widget_set_name(lbl, "boldlabel");
    gtk_widget_set_halign(lbl, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), lbl, 6, row, 1, 1);
    balance_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL,
                    -DIV_BALANCE_MAX, +DIV_BALANCE_MAX, 0.25);
    gtk_range_set_value(GTK_RANGE(balance_scale), div_split_balance);
    gtk_widget_set_tooltip_text(balance_scale,
                                "Trim the two ears against each other, up to 12 dB. "
                                "Slide toward the ear you want louder: the other ear "
                                "is brought down and this one left alone, so this "
                                "never asks for level the AF gain has not got.");
    gtk_grid_attach(GTK_GRID(grid), balance_scale, 7, row, 4, 1);
    g_signal_connect(balance_scale, "value_changed", G_CALLBACK(balance_cb), NULL);
    div_split_sensitive();
  }
#ifdef DIVERSITY_CAPTURE
  row++;
  //
  // DEVELOPMENT TOOLS. Recording. In the main grid rather than with the
  // auto controls, which are hidden in Manual. WAV is the audio output
  // (before the AF gain); Capture is the two antenna streams for offline
  // replay, with the audio beside it in captures/.
  //
  lbl = gtk_label_new("Record:");
  gtk_widget_set_name(lbl, "boldlabel");
  gtk_widget_set_halign(lbl, GTK_ALIGN_END);
  gtk_grid_attach(GTK_GRID(grid), lbl, 0, row, 2, 1);
  //
  // A capture survives the menu being closed, so the
  // button is set before its handler is connected and does not read as
  // the operator pressing it. It cannot work from a remote client: the
  // file is written by the analysis thread, on the radio.
  //
  divcap_b = gtk_toggle_button_new_with_label("Capture");
  gtk_widget_set_tooltip_text(divcap_b,
                              "Development tool. Record the two antenna streams as "
                              "the analysis thread sees them, for replaying offline, "
                              "and the audio output beside them (captures/ears-*). "
                              "Switches diversity on if it is off, in the objective "
                              "last used; works in Manual too. Stops by itself at "
                              "PIHPSDR_DIVCAP_SECONDS (default 60). The label counts "
                              "blocks written.");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(divcap_b), div_capture_active != 0);
  g_signal_connect(divcap_b, "toggled", G_CALLBACK(divcap_cb), NULL);
  gtk_grid_attach(GTK_GRID(grid), divcap_b, 2, row, 4, 1);

  if (radio_is_remote) { gtk_widget_set_sensitive(divcap_b, FALSE); }

  wav_b = gtk_toggle_button_new_with_label("WAV");
  gtk_widget_set_tooltip_text(wav_b,
                              "Development tool. Record the audio output before the "
                              "AF gain, both channels, 16-bit, to the wav/ folder, "
                              "with a CSV of the per-block state beside it. Press "
                              "again, or close this dialog, to stop. "
                              "The file is named for the time, frequency, mode and "
                              "what is presented (RX1 alone, a diversity objective, "
                              "or the ear split).");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(wav_b), ear_record_owner() == EAR_REC_WAV);
  g_signal_connect(wav_b, "toggled", G_CALLBACK(wav_cb), NULL);
  gtk_grid_attach(GTK_GRID(grid), wav_b, 7, row, 4, 1);

  if (radio_is_remote) { gtk_widget_set_sensitive(wav_b, FALSE); }

#endif
  row++;
  //
  // Container for the "manual" controls
  //
  //
  // A box, not a fixed: a fixed gives its child only its natural width, so the
  // nested grids' columns came out narrower than this grid's and every row
  // below the top ones sat further left, by more the further right the cell.
  // A box stretches the child across all 11 columns, and two homogeneous
  // grids of 11 columns with the same spacing have the same columns.
  //
  mcontainer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_grid_attach(GTK_GRID(grid), mcontainer, 0, row, 11, 1);
  GtkWidget *mgrid = gtk_grid_new();
  gtk_grid_set_column_homogeneous(GTK_GRID(mgrid), TRUE);
  gtk_grid_set_row_homogeneous(GTK_GRID(mgrid), TRUE);
  gtk_grid_set_column_spacing (GTK_GRID(mgrid), 5);
  gtk_grid_set_row_spacing (GTK_GRID(mgrid), 5);
  //
  // Sanitize the manual values before setting the sliders
  //
  sanitize_man_values();
  lbl = gtk_label_new("Gain (dB, coarse)");
  gtk_widget_set_name(lbl, "boldlabel");
  gtk_widget_set_halign(lbl, GTK_ALIGN_END);
  gtk_grid_attach(GTK_GRID(mgrid), lbl, 0, 0, 2, 1);
  gain_coarse_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, -25.0, +25.0, 0.5);
  gtk_range_set_value(GTK_RANGE(gain_coarse_scale), gain_coarse);
  gtk_grid_attach(GTK_GRID(mgrid), gain_coarse_scale, 2, 0, 8, 1);
  g_signal_connect(G_OBJECT(gain_coarse_scale), "value_changed", G_CALLBACK(gain_coarse_changed_cb), NULL);
  gtk_widget_add_events(gain_coarse_scale, GDK_SCROLL_MASK);
  g_signal_connect(G_OBJECT(gain_coarse_scale), "scroll-event", G_CALLBACK(my_scroll_cb), NULL);
  GtkWidget *gain_fine_label = gtk_label_new("Gain (dB, fine)");
  gtk_widget_set_name(gain_fine_label, "boldlabel");
  gtk_widget_set_halign(gain_fine_label, GTK_ALIGN_END);
  gtk_grid_attach(GTK_GRID(mgrid), gain_fine_label, 0, 1, 2, 1);
  gain_fine_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, -2.0, +2.0, 0.05);
  gtk_range_set_value(GTK_RANGE(gain_fine_scale), gain_fine);
  gtk_grid_attach(GTK_GRID(mgrid), gain_fine_scale, 2, 1, 8, 1);
  g_signal_connect(G_OBJECT(gain_fine_scale), "value_changed", G_CALLBACK(gain_fine_changed_cb), NULL);
  gtk_widget_add_events(gain_fine_scale, GDK_SCROLL_MASK);
  g_signal_connect(G_OBJECT(gain_fine_scale), "scroll-event", G_CALLBACK(my_scroll_cb), NULL);
  GtkWidget *phase_coarse_label = gtk_label_new("Phase (coarse)");
  gtk_widget_set_name(phase_coarse_label, "boldlabel");
  gtk_widget_set_halign(phase_coarse_label, GTK_ALIGN_END);
  gtk_grid_attach(GTK_GRID(mgrid), phase_coarse_label, 0, 2, 2, 1);
  phase_coarse_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, -180.0, 180.0, 2.0);
  gtk_range_set_value(GTK_RANGE(phase_coarse_scale), phase_coarse);
  gtk_grid_attach(GTK_GRID(mgrid), phase_coarse_scale, 2, 2, 8, 1);
  g_signal_connect(G_OBJECT(phase_coarse_scale), "value_changed", G_CALLBACK(phase_coarse_changed_cb), NULL);
  gtk_widget_add_events(phase_coarse_scale, GDK_SCROLL_MASK);
  g_signal_connect(G_OBJECT(phase_coarse_scale), "scroll-event", G_CALLBACK(my_scroll_cb), NULL);
  GtkWidget *phase_fine_label = gtk_label_new("Phase (fine)");
  gtk_widget_set_name(phase_fine_label, "boldlabel");
  gtk_widget_set_halign(phase_fine_label, GTK_ALIGN_END);
  gtk_grid_attach(GTK_GRID(mgrid), phase_fine_label, 0, 3, 2, 1);
  phase_fine_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, -5.0, 5.0, 0.1);
  gtk_range_set_value(GTK_RANGE(phase_fine_scale), phase_fine);
  gtk_grid_attach(GTK_GRID(mgrid), phase_fine_scale, 2, 3, 8, 1);
  g_signal_connect(G_OBJECT(phase_fine_scale), "value_changed", G_CALLBACK(phase_fine_changed_cb), NULL);
  gtk_widget_add_events(phase_fine_scale, GDK_SCROLL_MASK);
  g_signal_connect(G_OBJECT(phase_fine_scale), "scroll-event", G_CALLBACK(my_scroll_cb), NULL);
  gtk_container_add(GTK_CONTAINER(mcontainer), mgrid);
  //
  // Container for the "automatic" case
  //
  acontainer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_grid_attach(GTK_GRID(grid), acontainer, 0, row, 11, 1);
  GtkWidget *agrid = gtk_grid_new();
  gtk_grid_set_column_homogeneous(GTK_GRID(agrid), TRUE);
  gtk_grid_set_row_homogeneous(GTK_GRID(agrid), FALSE);
  gtk_grid_set_column_spacing (GTK_GRID(agrid), 5);
  gtk_grid_set_row_spacing (GTK_GRID(agrid), 5);
  lbl = gtk_label_new("Measure on");
  gtk_widget_set_name(lbl, "boldlabel");
  gtk_widget_set_halign(lbl, GTK_ALIGN_END);
  gtk_grid_attach(GTK_GRID(agrid), lbl, 0, 0, 2, 1);
  btn = gtk_combo_box_text_new();

  for (int i = 0; i < DIV_REF_NROWS; i++) {
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(btn), div_ref_labels[i]);
  }

  ref_combo = btn;
  gtk_combo_box_set_active(GTK_COMBO_BOX(btn), div_auto_ref);
  gtk_grid_attach(GTK_GRID(agrid), btn, 2, 0, 4, 1);
  g_signal_connect(btn, "changed", G_CALLBACK(ref_changed_cb), NULL);
  btn = gtk_check_button_new_with_label("Follow RX Filter");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(btn), div_auto_follow_filter);
  gtk_grid_attach(GTK_GRID(agrid), btn, 7, 0, 3, 1);
  g_signal_connect(btn, "toggled", G_CALLBACK(follow_cb), NULL);
  lbl = gtk_label_new("Window centre");
  gtk_widget_set_name(lbl, "boldlabel");
  gtk_widget_set_halign(lbl, GTK_ALIGN_END);
  gtk_grid_attach(GTK_GRID(agrid), lbl, 0, 1, 2, 1);
  //
  // Deliberately wide: the window is allowed outside the passband, and how
  // far is a function of the sample rate. div_bin_range() clamps to the
  // Nyquist limit for the rate in use and reports when it had to, which
  // the status line shows - a fixed range here would be wrong at three
  // rates out of four.
  //
  win_centre_btn = gtk_spin_button_new_with_range(-400000.0, 400000.0, 10.0);
  //gtk_widget_set_tooltip_text(centre_spin,
  //                            "Offset from the signal you are tuned to. In CW that is "
  //                            "the zero-beat note, one CW pitch away from the dial "
  //                           "frequency, so a centre of 0 sits on what you are "
  //                            "listening to in every mode.");
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(win_centre_btn), div_auto_centre);
  gtk_grid_attach(GTK_GRID(agrid), win_centre_btn, 2, 1, 4, 1);
  g_signal_connect(win_centre_btn, "value_changed", G_CALLBACK(centre_cb), NULL);
  lbl = gtk_label_new("Width");
  gtk_widget_set_name(lbl, "boldlabel");
  gtk_widget_set_halign(lbl, GTK_ALIGN_END);
  gtk_grid_attach(GTK_GRID(agrid), lbl, 6, 1, 1, 1);
  win_width_btn = gtk_spin_button_new_with_range(20.0, 40000.0, 10.0);
  gtk_spin_button_set_value(GTK_SPIN_BUTTON(win_width_btn), div_auto_width);
  gtk_grid_attach(GTK_GRID(agrid), win_width_btn, 7, 1, 4, 1);
  g_signal_connect(win_width_btn, "value_changed", G_CALLBACK(width_cb), NULL);
  lbl = gtk_label_new("Averaging (s)");
  //gtk_widget_set_tooltip_text(tau_label,
  //                            "Time constant for the gain/phase estimate. "
  //                            "Longer is steadier but follows fading more slowly. "
  //                            "RADE over an HF path usually wants several seconds; "
  //                            "a fast path - 20 m near the MUF, or the low bands - "
  //                            "wants a fraction of one, and Null wants the shortest "
  //                            "setting that still holds a lock. The scale is "
  //                            "geometric, so most of its travel is below five "
  //                            "seconds.");
  gtk_widget_set_name(lbl, "boldlabel");
  gtk_widget_set_halign(lbl, GTK_ALIGN_END);
  gtk_grid_attach(GTK_GRID(agrid), lbl, 0, 3, 2, 1);
  btn = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, DIV_TAU_STEPS, 1.0);
  gtk_scale_set_digits(GTK_SCALE(btn), 2);
  g_signal_connect(G_OBJECT(btn), "format-value", G_CALLBACK(tau_format_cb), NULL);
  tau_scale = btn;
  gtk_range_set_value(GTK_RANGE(btn), div_tau_to_pos(div_auto_tau));
  gtk_grid_attach(GTK_GRID(agrid), btn, 2, 3, 6, 1);
  g_signal_connect(G_OBJECT(btn), "value_changed", G_CALLBACK(tau_cb), NULL);
  gtk_widget_add_events(btn, GDK_SCROLL_MASK);
  g_signal_connect(G_OBJECT(btn), "scroll-event", G_CALLBACK(my_scroll_cb), NULL);
  lbl = gtk_label_new("Min coher. (%)");
  coh_label = lbl;
  gtk_widget_set_name(lbl, "boldlabel");
  gtk_widget_set_halign(lbl, GTK_ALIGN_END);
  gtk_grid_attach(GTK_GRID(agrid), lbl, 0, 4, 2, 1);
  //
  // Half-percent steps: the noise floor at the bottom of the travel is a
  // fraction of a percent on a wide window. See div_coh_range_update().
  //
  btn = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0.0, 95.0, 0.5);
  gtk_scale_set_digits(GTK_SCALE(btn), 1);
  gtk_range_set_value(GTK_RANGE(btn), 100.0 * div_auto_coherence_min);
  gtk_grid_attach(GTK_GRID(agrid), btn, 2, 4, 6, 1);
  g_signal_connect(G_OBJECT(btn), "value_changed", G_CALLBACK(coh_cb), NULL);
  gtk_widget_add_events(btn, GDK_SCROLL_MASK);
  g_signal_connect(G_OBJECT(btn), "scroll-event", G_CALLBACK(my_scroll_cb), NULL);
  coh_scale = btn;
  //
  // "Status" info at the bottom
  //
  btn = gtk_toggle_button_new_with_label("Hold");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(btn), div_auto_hold);
  //gtk_widget_set_tooltip_text(hold_b,
  //                            "Stop applying the loop's answer without stopping the "
  //                            "loop. The gain and phase controls become yours while "
  //                            "it is held, and releasing puts the tracked answer in "
  //                            "place in one step. The status line shows the tracked "
  //                            "value meanwhile, so the two can be compared.");
  gtk_grid_attach(GTK_GRID(agrid), btn, 8, 3, 3, 1);
  g_signal_connect(btn, "toggled", G_CALLBACK(hold_cb), NULL);
  hold_b = btn;
  btn = gtk_button_new_with_label("Invert");
  //gtk_widget_set_tooltip_text(invert_b,
  //                            "Swap Null and Sum. The two answers are 180 degrees "
  //                            "apart, so this is the quick way to tell whether the "
  //                            "array is pointed at the wanted signal or at the "
  //                            "interference. Does not apply to Best, which selects "
  //                            "an antenna rather than steering a null.");
  gtk_grid_attach(GTK_GRID(agrid), btn, 8, 4, 3, 1);
  g_signal_connect(btn, "clicked", G_CALLBACK(invert_cb), NULL);
  //
  // The status line: five columns side by side. See the note above
  // div_status_set().
  //
  GtkWidget *sgrid = gtk_grid_new();
  gtk_widget_set_halign(sgrid, GTK_ALIGN_START);

  for (int i = 0; i < DIV_COLS; i++) {
    status_col[i] = div_status_label(status_w[i]);
    gtk_grid_attach(GTK_GRID(sgrid), status_col[i], i, 0, 1, 1);
  }

  gtk_grid_attach(GTK_GRID(agrid), sgrid, 0, 8, 10, 1);
  //
  // Second line, from the left edge.
  //
  arm_label = div_status_label(-1);
  gtk_grid_attach(GTK_GRID(agrid), arm_label, 0, 9, 10, 1);
  gtk_container_add(GTK_CONTAINER(acontainer), agrid);
  //
  // devtest/everything: the WDSP Null panel, in the same place
  //
  wcontainer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_grid_attach(GTK_GRID(grid), wcontainer, 0, row, 11, 1);
  gtk_container_add(GTK_CONTAINER(wcontainer), wdsp_null_panel_new());
  //
  gtk_container_add(GTK_CONTAINER(content), grid);
  gtk_widget_show_all(dialog);

  //
  // No Min coherence row on RADE: see ref_changed_cb().
  //
  if (DIV_REF_IS_RADE(div_auto_ref)) {
    gtk_widget_hide(coh_label);
    gtk_widget_hide(coh_scale);
  }

  //
  gtk_widget_set_sensitive(win_centre_btn, NOT(div_auto_follow_filter));
  gtk_widget_set_sensitive(win_width_btn, NOT(div_auto_follow_filter));
  show_mode_panel();
  gtk_window_resize(GTK_WINDOW(dialog), 1, 1);
  status_timer = g_timeout_add(250, status_update_cb, NULL);
}
