/*
 * Checks that were written on feature/auto-diversity or
 * feature/diversity-binaural for features TEST does not have yet.
 *
 * A check guarded by one of these still runs and still prints its
 * figures. If it fails it is reported as KNOWN GAP and not counted, so the
 * suite says PASS on TEST without hiding what is missing. If it passes
 * while its gap is still defined, the test says so: the feature has
 * arrived, or the check has stopped testing it.
 *
 * When a feature is ported (docs/changes.md), delete its line here. The
 * check then counts again, which is the regression test for the port.
 */
#ifndef KNOWN_GAPS_H
#define KNOWN_GAPS_H

#define GAP_STANDDOWN          "fc0b3d1e: the combiner stands down on an empty band (decided against, T-026)"
#define GAP_CARRIER_FOLLOW     "41f8700c: the Carrier follow-filter flag's scheme-3 props migration (upstream dropped the schemes)"
#define GAP_WIRE_HELPERS       "42f68714: DIV_SETTINGS <-> wire conversion as functions (inline on TEST)"

/*
 * Not a gap to close: an accepted limitation, found by test_rates. At
 * 1536 kHz the bins are 23.4 Hz, a 100 Hz CW filter is under
 * DIV_CW_MIN_BINS, and the CW reference holds for good. A 100 Hz filter
 * on a 1.5 MHz span is not a sensible CW setting; the operator narrows the
 * span or widens the filter. Kept as a check so a change that alters it
 * is noticed. See "Limitations" in docs/test-noisefloor.md.
 */
#define GAP_CW_NARROW_1536     "limitation: CW does not act at 23.4 Hz bins (1536 kHz) with a 100 Hz filter"

/*
 * Not a feature still to port: upstream took this one out. f5a0ce9c
 * dropped the scheme-1 migration of diversity_auto_ref (and stopped
 * writing diversity_auto_ref_scheme), so a props file from before the
 * RADE passband reference was retired loads its old numbers as they are.
 * Tracked here rather than restored; see docs/changes.md.
 */
#define GAP_REF_SCHEME         "f5a0ce9c: upstream dropped the scheme-1 reference migration"

/*
 * Not ours to fix: upstream's work in progress, which we follow as it
 * comes (no report is being made; we mend what breaks on our side).
 * 770d2824 ("Towards WDSP auto-diversity")
 * put DIV_WDSP_FLOOR and DIV_WDSP_NNR at 1 and 2, so Sum, Null and Best
 * became 3, 4 and 5. The Diversity menu still lists Manual, Sum, Null,
 * Best and stores the row as the mode, so on upstream bdd7bd10 the row
 * "Sum" selects 1, which the engine treats as neither Sum nor Best (it
 * cancels, as Null does), "Null" selects 2 (likewise), "Best" selects 3
 * (Sum), and a props file saved with Sum loads as WDSP floor. The modes
 * only: the reference numbers are unchanged. Delete this line when
 * upstream puts the numbers and the menu back in step; a props file saved
 * before then needs its mode chosen once again.
 */
#define GAP_MODE_NUMBERING     "770d2824: upstream's WDSP modes renumbered Sum/Null/Best; the menu rows no longer match"

#include <stdio.h>

/*
 * For a whole check guarded by a gap: report it, and count it as passed
 * so it does not fail the suite. Call as ok = known_gap(ok, GAP_X).
 */
static inline int known_gap(int ok, const char *gap) {
  if (ok) {
    printf("  gap closed? this check passed with its gap still defined: %s\n", gap);
  } else {
    printf("  KNOWN GAP, not counted: %s\n", gap);
  }

  return 1;
}

#endif
