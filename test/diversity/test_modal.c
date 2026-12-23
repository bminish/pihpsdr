/*
 * The loop's settings are modal: one block per group of modes.
 *
 * The failure this exists to catch is a mode change handing the loop
 * settings chosen for a signal that is no longer there - the carrier
 * tracker hunting a carrier SSB does not have, or the narrow window set
 * up for one CW note swallowing an SSB passband whole. It is silent:
 * every control has a plausible value, and only the answer is wrong.
 *
 * Three things are checked:
 *
 *   1. Changing mode files the settings in force under the outgoing
 *      group and produces the incoming group's, and going back produces
 *      the first set again.
 *   2. All of them survive a save and restore.
 *   3. A props file written before the blocks existed - flat keys only -
 *      gives every group what the radio was last set to, which is the
 *      old single-block behaviour rather than a set of defaults.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
#include <gtk/gtk.h>
#include "mode.h"
#include "receiver.h"
#include "vfo.h"
#include "adc.h"
#include "diversity_auto.h"
#include "ref_slots.h"
#include "radio.h"

static RECEIVER rx0;
RECEIVER *receiver[8] = { &rx0 };
int receivers = 2, diversity_enabled = 0, radio_is_remote = 0;
int div_auto_mode = DIV_MANUAL;   /* TEST keeps these in radio.c */
int cw_keyer_sidetone_frequency = 800;
double auto_div_cos = 1.0, auto_div_sin = 0.0, div_gain = 0.0, div_phase = 0.0;
//
// The engine keeps the applied weight to itself and hands it to WDSP's
// diversity mixer through rx_set_div_rot(); the tests read it from here.
//
void rx_set_div_rot(double norm, double wr, double wi) { (void)norm; auto_div_cos = wr; auto_div_sin = wi; }
void wdsp_null_follow_mode(void) { }
double div_norm = 1.0;   /* the output-level normaliser; receiver.c applies it */
//
// The engine reads the two step attenuators as part of its analysis
// context, so a change of either restarts the statistics.
//
ADC adc[3];
int div_indep_att = 0;
struct _vfo vfo[MAX_VFOS];
void t_print(const char *f, ...) { (void)f; }
double myatof(const char *s) { return atof(s); }


/* ------------------------------------------------------------------ */
/* a property store the test drives directly                          */
/* ------------------------------------------------------------------ */

#define MAXPROPS 512
static struct { char name[128], value[128]; } props[MAXPROPS];
static int nprops;

const char *getProperty(const char *n) {
  for (int i = 0; i < nprops; i++) {
    if (!strcmp(props[i].name, n)) { return props[i].value; }
  }

  return NULL;
}

void setProperty(const char *n, const char *v) {
  for (int i = 0; i < nprops; i++) {
    if (!strcmp(props[i].name, n)) {
      snprintf(props[i].value, sizeof(props[i].value), "%s", v);
      return;
    }
  }

  if (nprops < MAXPROPS) {
    snprintf(props[nprops].name, sizeof(props[nprops].name), "%s", n);
    snprintf(props[nprops].value, sizeof(props[nprops].value), "%s", v);
    nprops++;
  }
}

static void props_clear(void) { nprops = 0; }

/* drop everything the modal blocks wrote, leaving the flat keys */
static void props_drop_groups(void) {
  int k = 0;

  for (int i = 0; i < nprops; i++) {
    if (strncmp(props[i].name, "diversity_group[", 16) != 0) { props[k++] = props[i]; }
  }

  nprops = k;
}

/* ------------------------------------------------------------------ */

static int fails;

static void check(const char *what, double got, double want) {
  const int ok = fabs(got - want) < 1e-6;

  if (!ok) { fails++; }

  printf("    %-24s %10.2f (want %10.2f)  %s\n", what, got, want, ok ? "OK" : "FAIL");
}

/*
 * A recognisable set of settings, so that a block turning up under the
 * wrong group is obvious rather than merely different.
 */
static void set_block(int ref, double centre, double width, double tau) {
  div_auto_ref = ref;
  div_auto_mode = DIV_AUTO_SUM;
  div_auto_follow_filter = 0;
  div_auto_centre = centre;
  div_auto_width = width;
  div_auto_tau = tau;
  div_band_centre = centre;
  div_band_width = width;
}

static void show_block(const char *what) {
  printf("  %s: ref %d, centre %.0f, width %.0f, tau %.1f\n",
         what, div_auto_ref, div_auto_centre, div_auto_width, div_auto_tau);
}

int main(void) {
  memset(&rx0, 0, sizeof(rx0));
  rx0.id = 0;
  rx0.sample_rate = 48000;
  memset(vfo, 0, sizeof(vfo));
  vfo[0].frequency = 7100000;
  vfo[0].ctun_frequency = 7100000;
  printf("Modal settings: one block per group of modes\n\n");
  /* ---------------------------------------------------------------- */
  printf("1. a mode change swaps one block for another\n");
  props_clear();
  diversity_auto_restore_state();
  /* arrive in SSB and set it up */
  diversity_auto_mode_changed(modeUSB);
  set_block(DIV_REF_BAND, -1500.0, 2600.0, 3.0);
  show_block("USB set to  ");
  /* AM: a different reference and a search region of its own */
  diversity_auto_mode_changed(modeAM);
  set_block(DIV_REF_CARRIER, 5000.0, 1000.0, 5.0);
  show_block("AM  set to  ");
  /* CW: a narrow window on one note */
  diversity_auto_mode_changed(modeCWU);
  set_block(DIV_REF_BAND, -700.0, 200.0, 1.0);
  show_block("CW  set to  ");
  diversity_auto_mode_changed(modeLSB);       /* same group as USB */
  show_block("back on LSB ");
  check("SSB centre", div_auto_centre, -1500.0);
  check("SSB width", div_auto_width, 2600.0);
  check("SSB tau", div_auto_tau, 3.0);
  diversity_auto_mode_changed(modeSAM);       /* same group as AM */
  show_block("back on SAM ");
  check("AM ref", div_auto_ref, DIV_REF_CARRIER);
  check("AM centre", div_auto_centre, 5000.0);
  check("AM width", div_auto_width, 1000.0);
  check("AM tau", div_auto_tau, 5.0);
  diversity_auto_mode_changed(modeCWL);       /* same group as CWU */
  show_block("back on CWL ");
  check("CW centre", div_auto_centre, -700.0);
  check("CW width", div_auto_width, 200.0);
  /* ---------------------------------------------------------------- */
  printf("\n2. every block survives a save and restore\n");
  diversity_auto_save_state();
  diversity_auto_restore_state();
  diversity_auto_mode_changed(modeUSB);
  show_block("USB after   ");
  check("SSB centre", div_auto_centre, -1500.0);
  check("SSB tau", div_auto_tau, 3.0);
  diversity_auto_mode_changed(modeDIGU);
  diversity_auto_mode_changed(modeAM);
  show_block("AM  after   ");
  check("AM ref", div_auto_ref, DIV_REF_CARRIER);
  check("AM centre", div_auto_centre, 5000.0);
  check("AM tau", div_auto_tau, 5.0);
  /* ---------------------------------------------------------------- */
  printf("\n3. a props file with flat keys only seeds every group\n");
  /*
   * What an operator upgrading has: one set of settings, written before
   * the blocks existed. Every group must come up carrying it, not a
   * default - the settings are theirs and nothing has been said about
   * any particular mode yet.
   */
  props_drop_groups();
  diversity_auto_restore_state();
  const int modes[] = { modeUSB, modeCWL, modeFMN, modeAM, modeDIGL, modeSPEC };
  const char *names[] = { "USB", "CWL", "FMN", "AM ", "DIGL", "SPEC" };

  for (int i = 0; i < 6; i++) {
    diversity_auto_mode_changed(modes[i]);
    printf("    %-4s ref %d centre %7.0f width %7.0f\n",
           names[i], div_auto_ref, div_auto_centre, div_auto_width);

    /* the flat keys were last written under CW, which was in force */
    if (div_auto_centre != -700.0 || div_auto_width != 200.0) { fails++; }
  }

  /* ---------------------------------------------------------------- */
  printf("\n4. the coherence threshold follows the reference, not the mode\n");
  /*
   * The four references do not compare the same quantity - gamma^2 over
   * the window, gamma^2 over the occupied bins, or a pilot signal
   * fraction - so one threshold cannot serve all four, and it is stored
   * per reference rather than per mode group. This is the check that it
   * moves with the reference and stays put across a mode change.
   */
  props_clear();
  diversity_auto_restore_state();
  diversity_auto_mode_changed(modeUSB);
  {
    static const struct { int ref; double coh; const char *name; } want[] = {
      { DIV_REF_BAND,       0.30, "Window"      },
      { DIV_REF_CARRIER,    0.55, "Carrier"     },
      { DIV_REF_DIGITAL_IQ, 0.20, "FSK/Digital" },
      { DIV_REF_RADE_V1,    0.00, "RADE V1"     },
    };
    const int n = (int)(sizeof(want) / sizeof(want[0]));

    /* set one per reference, the way the menu does on a reference change */
    for (int i = 0; i < n; i++) {
      tool_ref_recall(want[i].ref);
      div_auto_ref = want[i].ref;
      div_auto_coherence_min = want[i].coh;
      tool_ref_store(want[i].ref);
    }

    /* each must come back on its own */
    for (int i = 0; i < n; i++) {
      tool_ref_recall(want[i].ref);
      printf("    %-11s -> %.2f\n", want[i].name, div_auto_coherence_min);
      check(want[i].name, div_auto_coherence_min, want[i].coh);
    }

    /* and survive a mode change, a save and a restore */
    diversity_auto_mode_changed(modeCWL);
    diversity_auto_mode_changed(modeUSB);
    diversity_auto_save_state();
    diversity_auto_restore_state();
    diversity_auto_mode_changed(modeUSB);

    for (int i = 0; i < n; i++) {
      tool_ref_recall(want[i].ref);
      check(want[i].name, div_auto_coherence_min, want[i].coh);
    }
  }
  /* ---------------------------------------------------------------- */
  printf("\n5. a props file without the per-reference keys seeds all four\n");
  /*
   * The upgrade case again. A file written before the threshold became
   * modal has one diversity_auto_coherence_min and nothing else, and
   * every reference has to come up carrying it - which is exactly the
   * behaviour that file was written under.
   */
  {
    props_clear();
    setProperty("diversity_auto_coherence_min", "0.42");
    diversity_auto_restore_state();
    static const int refs[] = { DIV_REF_BAND, DIV_REF_CARRIER, DIV_REF_DIGITAL_IQ };
    static const char *names2[] = { "Window", "Carrier", "FSK/Digital" };

    for (int i = 0; i < 3; i++) {
      tool_ref_recall(refs[i]);
      printf("    %-11s -> %.2f\n", names2[i], div_auto_coherence_min);
      check(names2[i], div_auto_coherence_min, 0.42);
    }
  }
  /* ---------------------------------------------------------------- */
  printf("\n6. a fresh install: CW on CW at 0.2 s, AM on Carrier, digital on FSK/Digital\n");
  /*
   * LC-019. Nothing saved at all: the CW group comes up on the CW
   * reference with its own window and threshold and 0.2 s averaging, and
   * no other group moves. Section 3 is the other half - a file with
   * settings of its own keeps them in CW too.
   */
  {
    props_clear();
    diversity_auto_restore_state();
    diversity_auto_mode_changed(modeCWU);
    printf("    CWU  ref %d tau %.2f width %.0f coh %.2f\n",
           div_auto_ref, div_auto_tau, div_auto_width, div_auto_coherence_min);
    check("CW ref", div_auto_ref, DIV_REF_CW);
    check("CW tau", div_auto_tau, 0.2);
    check("CW width", div_auto_width, div_cw_width);
    check("CW threshold", div_auto_coherence_min, div_cw_cohmin);
    /* the other groups take whatever the (absent) flat keys left in force */
    diversity_auto_mode_changed(modeUSB);
    printf("    USB  ref %d\n", div_auto_ref);

    if (div_auto_ref == DIV_REF_CW) { fails++; }
    /* LC-061: AM-family starts on Carrier, digital on FSK/Digital */
    diversity_auto_mode_changed(modeAM);
    check("AM ref", div_auto_ref, DIV_REF_CARRIER);
    check("AM width", div_auto_width, div_carrier_width);
    check("AM threshold", div_auto_coherence_min, div_carrier_cohmin);
    diversity_auto_mode_changed(modeDIGU);
    check("DIGU ref", div_auto_ref, DIV_REF_DIGITAL_IQ);
    check("DIGU width", div_auto_width, div_digital_width);
    check("DIGU threshold", div_auto_coherence_min, div_digital_cohmin);
  }
  /* ---------------------------------------------------------------- */
  printf("\n7. a mode change starts and stops the engine with the objective\n");
  /*
   * LC-088. The engine runs in Sum, Null and Best only. Each group has its
   * own objective, so changing group has to bring the engine up or take it
   * down, and so do settings arriving from a client.
   */
  {
    static const char *names3[] = { "Manual", "Floor", "NNR", "Sum", "Null", "Best", "WDSP" };
    diversity_enabled = 1;

    for (int how = 0; how < 2; how++) {
      for (int from = DIV_MANUAL; from <= DIV_WDSP; from++) {
        for (int to = DIV_MANUAL; to <= DIV_WDSP; to++) {
          DIV_SETTINGS set;
          diversity_auto_stop();
          props_clear();
          diversity_auto_restore_state();
          diversity_auto_mode_changed(modeAM);
          set_block(DIV_REF_BAND, 0.0, 2600.0, 3.0);
          div_auto_mode = to;
          diversity_auto_get_settings(&set);
          diversity_auto_mode_changed(modeUSB);
          set_block(DIV_REF_BAND, 0.0, 2600.0, 3.0);
          div_auto_mode = from;
          diversity_auto_restart();

          if (how == 0) {
            diversity_auto_mode_changed(modeAM);
          } else {
            diversity_auto_apply_settings(&set, DIV_ACTION_NONE);
          }

          const int want = to >= DIV_AUTO_SUM && to <= DIV_AUTO_BEST;

          if (div_auto_mode != to || div_auto_running != want) {
            fails++;
            printf("    %-8s %-6s -> %-6s engine %d (want %d)  FAIL\n",
                   how ? "settings" : "group", names3[from], names3[to], div_auto_running, want);
          }
        }
      }
    }

    diversity_auto_stop();
    diversity_enabled = 0;
    printf("    49 moves by mode group, 49 by settings\n");
  }
  printf("\n%s\n", fails ? "FAIL" : "PASS");
  return fails ? 1 : 0;
}
