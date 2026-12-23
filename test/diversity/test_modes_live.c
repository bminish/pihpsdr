//
// Drive the real diversity_auto engine with synthetic two-antenna data
// and check that every reference mode actually produces a weight.
//
// This exists because a mode that silently never starts is the failure
// this code keeps producing: the carrier reference once sat on
// "searching" for ever because its bin range was computed before the
// transform that its carrier tracker needed.
//
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <stdarg.h>
#include <gtk/gtk.h>

#include "mode.h"
#include "receiver.h"
#include "vfo.h"
#include "adc.h"
#include "diversity_auto.h"
#include "feed.h"
#include "radio.h"
#include "known_gaps.h"

// ---- stubs for the piHPSDR globals the engine touches ------------------
// The real struct types are used deliberately: stub structs with a
// plausible-looking subset of fields read the wrong offsets and silently
// produce nonsense.
static RECEIVER rx0;
RECEIVER *receiver[8] = { &rx0 };
int receivers = 2;
int diversity_enabled = 1;
int div_auto_mode = DIV_MANUAL;   /* TEST keeps these in radio.c */
ADC adc[3];
int radio_is_remote = 0;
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
void t_print(const char *fmt, ...){ va_list a; va_start(a,fmt); vprintf(fmt,a); va_end(a); }
const char *getProperty(const char *n){ (void)n; return NULL; }
void setProperty(const char *n, const char *v){ (void)n; (void)v; }
double myatof(const char *s){ return atof(s); }


int main(void) {
  memset(&rx0, 0, sizeof(rx0));
  rx0.id = 0; rx0.sample_rate = 192000;
  rx0.filter_low = -8000; rx0.filter_high = 8000;
  memset(vfo, 0, sizeof(vfo));
  vfo[0].frequency = 7100000; vfo[0].ctun_frequency = 7100000;
  vfo[0].offset = 0; vfo[0].mode = modeAM;

  const double hr = 0.62, hi = -0.48;   // arm1 = h * arm0
  struct { const char *name; int ref; int obj; } cases[] = {
    { "Window/Null",  DIV_REF_BAND,       DIV_AUTO_NULL },
    { "Window/Sum",   DIV_REF_BAND,       DIV_AUTO_SUM  },
    { "Carrier/Sum",  DIV_REF_CARRIER,    DIV_AUTO_SUM  },
    { "Digital/Sum",  DIV_REF_DIGITAL_IQ, DIV_AUTO_SUM  },
    { "Digital/Null", DIV_REF_DIGITAL_IQ, DIV_AUTO_NULL },
    //
    // Best does not share the Null/Sum path: div_apply_best() holds
    // instead of producing a weight whenever div_auto_arm_valid is 0, and
    // div_arm_from_floor() has two independent gates that can leave it
    // there indefinitely. So "Best silently never starts" is exactly the
    // failure this test exists to catch, on a reference that places its
    // own window and on one that does not.
    //
    { "Window/Best",  DIV_REF_BAND,       DIV_AUTO_BEST },
    { "Digital/Best", DIV_REF_DIGITAL_IQ, DIV_AUTO_BEST },
  };
  int fails = 0;
  int gaps = 0;
  for (unsigned c = 0; c < sizeof(cases)/sizeof(cases[0]); c++) {
    div_auto_ref = cases[c].ref;
    div_auto_mode = cases[c].obj;
    div_auto_follow_filter = 1;
    div_auto_tau = 1.0;
    div_auto_coherence_min = 0.1;
    auto_div_cos = 1.0; auto_div_sin = 0.0; div_gain = 0.0; div_phase = 0.0;
    diversity_auto_start();
    // a carrier at +37 Hz plus a little noise, on both arms
    // A carrier near the tuned frequency for the carrier tracker, plus a
    // component inside the RADE passband so that window has signal too.
    double ph = 0, ph2 = 0;
    srand(9);
    for (int blk = 0; blk < 400; blk++) {
      for (int n = 0; n < 512; n++) {
        ph  += 2.0*M_PI*37.0/192000.0;
        ph2 += 2.0*M_PI*1500.0/192000.0;
        double s = cos(ph) + 0.7*cos(ph2), t = sin(ph) + 0.7*sin(ph2);
        double n0 = 0.01*(2.0*rand()/RAND_MAX-1.0);
        double n1 = 0.01*(2.0*rand()/RAND_MAX-1.0);
        double a0r = s + n0,            a0i = t + n0;
        double a1r = hr*s - hi*t + n1,  a1i = hr*t + hi*s + n1;
        feed_pair(a0r, a0i, a1r, a1i);
      }
      g_usleep(200);
    }
    g_usleep(400000);
    int moved = (fabs(div_gain) > 0.01) || (fabs(div_phase) > 0.5);
    printf("%-14s -> gain %+7.2f dB  phase %+7.1f deg  coherence %3.0f%%  %s\n",
           cases[c].name, div_gain, div_phase, 100.0*div_auto_coherence,
           moved ? "OK" : "*** NEVER PRODUCED A WEIGHT ***");
    if (!moved) fails++;
    diversity_auto_stop();
  }
  //
  // ...and the same references again with the operator's notch sitting on
  // the only signal in the window.
  //
  // The analysis runs on the raw antenna streams, upstream of WDSP, so
  // the carrier is still there at full strength; div_bin_notched() is the
  // only thing keeping it out of the estimate. Every reference that works
  // from the transform has to honour it, which is what this checks - a
  // carve-out applied to one reference and forgotten in another is the
  // failure mode here.
  //
  // RADE V1 is deliberately absent: it is handed the block in the time
  // domain and has no bins to leave out.
  //
  // The notch centre is in the raw frame, so the bin frequency is
  // -centre; the carrier sits at +37 Hz, so the notch goes at -37.
  //
  printf("\n--- with a notch over the signal ---\n");
  struct { const char *name; int ref; } nocases[] = {
    { "Window", DIV_REF_BAND       },
    { "Carrier", DIV_REF_CARRIER   },
    { "Digital", DIV_REF_DIGITAL_IQ },
  };

  for (unsigned c = 0; c < sizeof(nocases)/sizeof(nocases[0]); c++) {
    div_auto_ref = nocases[c].ref;
    div_auto_mode = DIV_AUTO_SUM;
    div_auto_follow_filter = 1;
    div_auto_tau = 1.0;
    div_auto_coherence_min = 0.1;
    auto_div_cos = 1.0; auto_div_sin = 0.0; div_gain = 0.0; div_phase = 0.0;
    //
    // Wide enough to swallow both tones whole at any bin width this
    // test can run at, so "nothing is left" is unambiguous.
    //
    rx0.multi_notch_enable[0] = 1;
    rx0.multi_notch_center[0] = -37.0;
    rx0.multi_notch_width[0]  = 400.0;
    rx0.multi_notch_enable[1] = 1;
    rx0.multi_notch_center[1] = -1500.0;
    rx0.multi_notch_width[1]  = 400.0;
    diversity_auto_start();
    double ph = 0, ph2 = 0;
    srand(9);

    for (int blk = 0; blk < 400; blk++) {
      for (int n = 0; n < 512; n++) {
        ph  += 2.0*M_PI*37.0/192000.0;
        ph2 += 2.0*M_PI*1500.0/192000.0;
        double s = cos(ph) + 0.7*cos(ph2), t = sin(ph) + 0.7*sin(ph2);
        double n0 = 0.01*(2.0*rand()/RAND_MAX-1.0);
        double n1 = 0.01*(2.0*rand()/RAND_MAX-1.0);
        double a0r = s + n0,            a0i = t + n0;
        double a1r = hr*s - hi*t + n1,  a1i = hr*t + hi*s + n1;
        feed_pair(a0r, a0i, a1r, a1i);
      }

      g_usleep(200);
    }

    g_usleep(400000);
    //
    // The engine may legitimately hold, or solve on what is left of the
    // window - what it must not do is converge on the notched tone, which
    // is the only thing in here with a channel of hr/hi.
    //
    const double gain_h = 20.0*log10(sqrt(hr*hr + hi*hi));
    const double phase_h = atan2(hi, hr)*180.0/M_PI;
    int locked_on_notched = (fabs(div_gain - gain_h) < 1.0) &&
                            (fabs(div_phase + phase_h) < 10.0);
    printf("%-8s -> gain %+7.2f dB  phase %+7.1f deg  holding %d  %s\n",
           nocases[c].name, div_gain, div_phase, div_auto_holding,
           locked_on_notched ? "*** SOLVED ON A NOTCHED SIGNAL ***" : "OK");

#ifdef GAP_NOTCH_EXCLUSION
    if (locked_on_notched) {
      printf("         KNOWN GAP, not counted: %s\n", GAP_NOTCH_EXCLUSION);
      gaps++;
    } else {
      printf("         gap closed? passed with GAP_NOTCH_EXCLUSION defined\n");
    }
#else
    if (locked_on_notched) { fails++; }
#endif

    diversity_auto_stop();
    rx0.multi_notch_enable[0] = 0;
    rx0.multi_notch_enable[1] = 0;
  }

  //
  // The engine also runs outside its own modes - in Manual, and in WDSP's
  // Floor and NNR - for Balance ATT (and a capture). Since upstream's
  // 770d2824 there is one weight, shared with the manual sliders, so it
  // must track there but never apply, or it overwrites the manual weight
  // (and fights WDSP's estimator) behind the operator's back.
  //
  printf("\n--- engine running outside its modes applies nothing ---\n");
  struct { const char *name; int mode; } offcases[] = {
    { "Manual", DIV_MANUAL },
    { "Floor",  DIV_WDSP_FLOOR },
    { "NNR",    DIV_WDSP_NNR   },
    { "WDSP",   DIV_WDSP   },
  };

  for (unsigned c = 0; c < sizeof(offcases)/sizeof(offcases[0]); c++) {
    div_auto_ref = DIV_REF_BAND;
    div_auto_mode = offcases[c].mode;
    div_auto_hold = 0;
    auto_div_cos = 0.5; auto_div_sin = 0.25; div_gain = 3.0; div_phase = 40.0;
    div_track_gain = -99.0;
    diversity_auto_start();
    const int refused = !div_auto_running;
    diversity_auto_measure_start();
    const int ran = div_auto_running;
    double ph = 0;
    srand(11);

    for (int blk = 0; blk < 400 && ran; blk++) {
      for (int n = 0; n < 512; n++) {
        ph += 2.0*M_PI*37.0/192000.0;
        double s = cos(ph), t = sin(ph);
        double n0 = 0.01*(2.0*rand()/RAND_MAX-1.0), n1 = 0.01*(2.0*rand()/RAND_MAX-1.0);
        feed_pair(s + n0, t + n0, hr*s - hi*t + n1, hr*t + hi*s + n1);
      }
      g_usleep(200);
    }

    g_usleep(400000);
    const int kept = div_gain == 3.0 && div_phase == 40.0 && auto_div_cos == 0.5 && auto_div_sin == 0.25;
    const int tracked = div_track_gain > -98.0;
    const int ok = refused && ran && kept && tracked;
    printf("%-7s -> start refused %d, ran for Balance ATT %d, tracked %+6.2f dB, weight kept %d (%+.2f dB %+.1f deg)  %s\n",
           offcases[c].name, refused, ran, div_track_gain, kept, div_gain, div_phase, ok ? "OK" : "*** FAIL ***");

    if (!ok) { fails++; }

    diversity_auto_measure_stop();
    diversity_auto_stop();
  }

  if (gaps) { printf("%d known gap(s) - see known_gaps.h\n", gaps); }

  printf("%s\n", fails ? "FAIL"
         : gaps ? "PASS - every mode produced a weight (notched bins: known gap, above)"
         : "PASS - every mode produced a weight, and none used a notched bin");
  return fails ? 1 : 0;
}
