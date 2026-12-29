# Reconcile with upstream, 2026-10-08

Part of the local-change register: [changes.md](../../../changes.md).

dl1ycf took our series. This is the record of what he took, how that was
checked, what is left on our side, and what is worth a decision. It is
the first re-sync that was not a rebase of our commits over his: his
`TEST` now contains our source.

## What upstream did

`f05546e3` ("Aligned with BM's auto diversity repository", 2026-10-08) is
one commit: 10 files, +2654 −423, taking `diversity_auto.c/.h`,
`diversity_menu.c`, `rade_correlator.c/.h`, `radio.c/.h`, `receiver.c`,
`rx_panadapter.c` and `client_server.c` in a state that matches our `TEST`
at `8b13f572` (LC-047) apart from the lines listed below. The series is squashed: `git cherry`
finds no equivalent patch for any LC, so it cannot be used to tell what
was taken. Two other commits came with it, both TCI audio and neither
ours: `b5be5b73` and `6ce76a30`.

## How "carried" was checked

Not by commit, because the squash defeats that, but by tree. For the ten
files, `git diff upstream/TEST TEST` (before this re-sync, ignoring the
two TCI commits we had not merged) is **seven lines in three files**:

| Where | Upstream has | We had | Resolution |
|---|---|---|---|
| `radio.c`, `radio_restore_state()` | `diversity_auto_restore_state()` last in the `!radio_is_remote` block, after `vfo_restore_state()` | the call beside the manual diversity gain and phase (LC-001) | **take upstream's.** It is equivalent: the function only reads the props file, and no receiver exists yet at either place, so `diversity_auto_mode_changed()` cannot have run. The comment in the function that said the mode was not yet restored was true only of our placement, and is corrected (LC-048). |
| `radio.c`, `rx_panadapter.c` | three blank lines | none | left as upstream has them |

Everything else in those ten files is identical, so every `LC` whose code
lives in them is **in upstream**, including LC-006 to LC-047 as they stood
at `8b13f572` (LC-001 in his placement). Nothing was found missing.

What upstream does *not* have, because it was never meant to go: the
capture module (`src/diversity_capture.[ch]`), `.gitignore` entries,
`test/` and `docs/`. (Two hours later `f9803763` added our `Makefile`
DIVCAP block to his tree, identical to ours, without the module: see
"Follow-up commit" below.)

## Status after the re-sync

| Group | Status |
|---|---|
| LC-001, LC-002, LC-006 to LC-020, LC-023 to LC-047 (all of the series) | **Upstream**, in `f05546e3`. Written up in the topic files, which stay as the record of what each is and why. |
| LC-005, LC-021 | Upstream earlier, unchanged. |
| LC-015, PR [#150](https://github.com/dl1ycf/pihpsdr/pull/150) | Upstream through `f05546e3`; the PR was closed as superseded on 2026-10-08. |
| LC-003, LC-004 | Still **Deferred (client)**; not in his tree. |
| LC-022 | Still **Dropped**. |
| LC-048 | New, **Local**: two stale comments found by this re-sync. |
| LC-049 | New, **Local**: the reference-only code cut. |

## What remains on our side

- **Comments only (LC-048).** `diversity_auto.h` still said z0 comes from
  "ADC0" and z1 from "ADC1": arm 0 is RX1's ADC. And the restore
  comment above. Both are in files upstream now owns, so they are
  changes to his tree like any other.
- **Tooling** (never sent upstream, see below): the capture module and
  its Makefile block, `test/diversity`, the findings and docs. All
  replayed onto his tree; `make`, `make DIVCAP=1` and `make -C
  test/diversity run` pass.
- **To port from `feature/auto-diversity`**, as before and not touched by
  his commit: time-based slew, 0.5 s default averaging, the
  Carrier tooltip. (Stand-down was decided against on 2026-10-14: T-026.) (The 24/12/6 Hz Resolution menu was ported afterwards
  from `test/auto-bins` as LC-051, and then replaced by Auto, LC-052 and
  LC-053: see below.)
- **Client/server**: LC-003, LC-004 and the faults in
  [open-items.md](../../../changes/open-items.md) stand. `client_server.c` is identical
  to ours, so nothing there changed.
- **Not carried** by anyone: the 6 Hz default bins (dropped earlier).

## Follow-up commit `f9803763` (2026-10-08)

"Updated copyright messages". Taken the same day. It does two things that
matter here:

- It adds a copyright line for the owner (Brendan Minish, EI6IZ) to
  `diversity_auto.[ch]` and `rade_correlator.[ch]`, and tidies the header
  of `pipewire.c` and `store.h`. The `pipewire.c` header had credited an AI
  coding assistant; it no longer does. **Rule: tools get no copyright and
  no credit in code.** Nothing of ours in `src/`, `test/` or the
  `Makefile` does (checked).
- It adds our `Makefile` DIVCAP block to his tree, byte for byte, but not
  `src/diversity_capture.[ch]`. So `make DIVCAP=1` fails in his tree for a
  missing file, and "upstream has the hooks but not the Makefile block"
  above is no longer true. Open: offer him the module, or ask him to drop
  the block. Ours is unchanged either way.

Our `TEST` was replayed onto it (114 commits, no conflicts; the only
change to the tree is his `src/` lines), so this is a rebase, not a
fast-forward: `origin/TEST` needed a force-push after the earlier one (done
2026-10-14, after the second rebase onto `61f9a023`).

## `test/auto-bins` pulled in (2026-10-08)

The auto-bin work (Averaging cap, Resolution 24/12/6 Hz, Auto, the
status-line coherence; 26 commits on the old tip `8b13f572`) was replayed
onto the rebuilt `TEST`. Its LC numbers collided with LC-048 and LC-049
(taken above), so they moved up by two: **LC-048..052 on the branch are
LC-050..054 here** (messages, docs and code comments renumbered on a copy
of the branch before the replay; `test/auto-bins` itself is untouched, and
`backup/auto-bins-pre-pull-20261008` marks it). Register rows wording
edited by later docs commits were de-duplicated by hand. The two built
binaries `radev2_iq` and `score_radev2` that `f546f2c5` had committed were
dropped and gitignored.

## What upstream now holds that we said would stay local

Both were true until `f05546e3`, and the rules and the workflow notes said
so. They are not true now.

1. **The capture hooks.** `diversity_auto.c` (8 `#ifdef DIVERSITY_CAPTURE`
   blocks) and `diversity_menu.c` (5) carry the instrument's hooks,
   including `#include "diversity_capture.h"`, which his tree does not
   contain. Inert in a normal build; but `-DDIVERSITY_CAPTURE` against his
   tree cannot build, and the comments in the hooks ("never sent
   upstream", "delete before submission") are wrong in his file.
2. **The reference-only code** (cut by LC-049). LC-006's Coherence-weighted accumulation
   (`coherence_weighted` in `div_process_block()`) and LC-016's RADE V1
   quality comparison against `div_auto_coherence_min` were to be deleted
   when a PR was cut, because nothing in the radio reaches them and only
   `run_ref` uses them. They are in his tree.
3. **Citations of our register.** Three comments cite it:
   `diversity_auto.c` (LC-029, twice) and `rade_correlator.c` (LC-014, "in
   docs/changes.md"). His tree has no such file.

## Decisions

Decided 2026-10-08 (owner):

1. **DIVCAP stays whole in our `TEST`** (restated 2026-10-15 by the owner: ours and local, an option we keep, never going upstream): the module, the Makefile block,
   the `.gitignore` entries and the hooks in `diversity_auto.c` and
   `diversity_menu.c`, as they are. **It goes entirely when this work goes
   to `main`.** The removal is clean by construction: every piece is
   either a whole file (`src/diversity_capture.[ch]`), a block between
   `#ifdef DIVERSITY_CAPTURE` and its `#endif`, or inside the Makefile's
   `ifdef DIVCAP` conditional, and
   `test/diversity/devtools/remove.sh` (dry run by default, `--do` to
   act) strips them. *Not re-run on 2026-10-08:* run it dry first when the
   time comes and check that it still finds all 13 hook blocks and the
   Makefile block, since upstream's tree now carries the hooks (22 blocks: 13 in
   `diversity_auto.c`, 9 in `diversity_menu.c`; the "13" counted on
   2026-10-08 was before LT-027). Until then the hook comments saying "never
   sent upstream" are wrong about his tree but are left, because the code is
   left intact.
2. **The reference-only code is cut here** (LC-049): see its write-up in
   [lc-gate.md](lc-gate.md#lc-049). He will pull it again.
3. **PR #150 is closed**, superseded by `f05546e3`.
4. **Force-push**: only with the owner's OK; given 2026-10-08 and again 2026-10-14 (history.md).
5. **Docs are ours and stay.** The comments in his source that cite our
   register (LC-029 twice, LC-014) are left as they are.

## What was done, mechanically

```sh
git tag backup/TEST-pre-rebase-20261008 TEST        # the old series, 125 commits
git switch -c TEST-rebase-20261008 upstream/TEST
# replay every commit that is not an LC commit (78): the LT tooling and
# the docs; where one conflicted on diversity_auto.c/.h or diversity_menu.c
# the tree already had the final form, so take it; on docs, take the
# commit's own version
```

The 47 LC commits are not replayed: their effect is already in the tree.
Two things rode inside LC commits and were carried by hand: LC-035's
rewording of `diversity_capture.h` (our file) and two history lines that
LC-039 and LC-040 had added. Before the documentation edits that
follow this page, the new tip's `docs/`, `test/`, `Makefile` and capture
module equalled the old tip's.

## 2026-10-15: the second reconcile

**What upstream did.** Two commits since `61f9a023`: `aa97b063` (a two-tone
signal for `hpsdrsim`, not ours) and `07ae1f56` ("updated AUTO DIVERSITY by
aligning with Brendan's repo", 3 files, +412 −381). The second takes our
pending series LC-048 to LC-058 in `diversity_auto.c/.h` and
`diversity_menu.c`, again as one squashed commit, so `git cherry` is no use
and the check is by tree.

**How "taken" was checked.** `git diff upstream/TEST backup/TEST-pre-rebase-20261015
-- src` (our old tip against his):

| Difference | What it is |
|---|---|
| `diversity_auto.c`, 20 lines | LC-056's panadapter repaint in `diversity_client_set_status()` and the `rx_panadapter.h` include: **he dropped them** (his reason: a repaint must wait for complete pixel samples; see [lc-settings.md](lc-settings.md#lc-056)). Everything else in the three files is identical to ours. |
| `Makefile` | Our DIVCAP block (LT-029) is not in his; the `hpsdrsim` rules without `sintab` are his (`aa97b063`). |
| `.gitignore`, `src/diversity_capture.[ch]` | Ours (LT-001): not in his. |
| `hpsdrsim.c/.h`, `newhpsdrsim.c` | His, not ours. |

So LC-048 to LC-058 are **accepted**, LC-056 in his form.

**What was done.** `TEST` rebuilt on `07ae1f56` by replaying the commits that
carry no `Local-Change:` trailer (tooling and docs) from the old tip, backup
tag `backup/TEST-pre-rebase-20261015`: 16 commits replayed, one dropped
(LT-027's code is already in his tree; the docs commit for it was kept). No
conflict except LT-027's, resolved by keeping his. Afterwards the 13 test
stubs for `rx_panadapter_update()` were removed (LT-032), the register moved
LC-048 to LC-058 to [accepted.md](accepted.md), and the docs were brought up
to date. Both builds link (DIVCAP checked by symbol), the suite gives the same
result as before (7 PASS, the known-gap lines). Force-pushed to `origin/TEST`
with the owner's OK (`302a9149` to `2a0dd63c`).

**Left on our side.** Only the local layer: `src/diversity_capture.[ch]`, the
`Makefile` DIVCAP block, `.gitignore` lines, `test/`, `docs/`. Nothing in
`src/diversity_*.c/.h` differs from his tree.


---

# 2026-10-30, the third reconcile

`30b327e2` ("some updates and alignment with BMs auto-div version", 2026-10-27)
is one commit on top of `5cfea121`, 14 files, +239 -230.

**How "carried" was checked.** By tree, as before. `git diff upstream/TEST
history/backup/TEST-pre-rebase-20261030 -- src/diversity_auto.c
src/diversity_auto.h src/diversity_menu.c src/client_server.c
src/client_server.h src/radio.h` is **empty**: all six files are identical to
our tip, so LC-059, LC-060, LC-061, LC-062 and LC-063 are accepted exactly as
written, including the settings command's 244-byte layout, `spare[4]` and
`CLIENT_SERVER_VERSION` `0x01310002`.

**What else it holds (his, not ours).** `client_thread.c`, `radio.c`
(the client threads start in `radio_client_start()`, and `audio_open_output()`
is tested `< 0`), `profiles.c` (local audio keys no longer restored from the
mode sets), `new_protocol.c`, `newhpsdrsim.c`, `wdsp/linux_port.[ch]`,
`wdsp/wdsp_align.h`. None touches the diversity engine; the suite is
unaffected.

**What was done.** Backup `history/backup/TEST-pre-rebase-20261030`; new branch
from `upstream/TEST`; the 28 commits without a `Local-Change:` trailer replayed
(docs conflicts resolved by taking the replayed version, then rewritten). Five
commits skipped as upstream: LC-059, LC-060, LC-061 (a commit with no trailer),
LC-062, LC-063. One thing rode inside a skipped commit: LC-061's
`test_modal.c` checks, now LT-037. `make -C test/diversity run` passes.

**Left on our side.** As before: `src/diversity_capture.[ch]`, the `Makefile`
DIVCAP block, `.gitignore`, `test/`, `docs/`. Nothing in `src/diversity_*.c/.h`
differs from his tree. The only open points with him are E3 to E5 and the
doubled `div_auto_mode`.

## 2026-11-21: re-sync onto `a6894cb5` (no LC taken)

`upstream/TEST` moved from `60e6f8dd` to `a6894cb5` (16 commits, 2026-11-10 to
2026-11-20). None of them is ours and none touches `src/diversity_*`; the
register is unchanged (57 accepted, none pending).

**What it holds.** The consolidated WDSP (`8c915c71`, `9dd93883`,
`b71a9fae`): `wdsp.h` declares every export as `WDSP_API` in sorted order,
`linux_port.[ch]` is replaced by `wdsp_platform.h` and
`wdsp_platform_posix.c` (timed waits on a CLOCK_MONOTONIC condition variable,
`InterlockedIncrement` returning the new value), `dexchange()` copies its
input before releasing the output, and the WDSP threads are named. Also:
PipeWire output declared as FL/FR (`02dcb49c`, the same fix the binaural
branch had carried), the step attenuators of unused ADCs set to maximum
(`fb3c6e7e`, `25e879fe`; diversity counts both ADCs as used), separate RIT
and XIT steps, the VFO menu overhaul, TCI waiting for the MOX change, the
CAT/TCI long-jump fix, preferences saved first at shutdown, and the
PURESIGNAL feedback level on Saturn PCB V3.

**What was done.** Backup tag `backup/TEST-pre-rebase-20261121` (`10f40865`);
`TEST` rebuilt as `upstream/TEST` plus the one tooling commit, replayed
without conflict. Our layer is unchanged: `git diff
backup/TEST-pre-rebase-20261121 TEST -- docs test tools Makefile .gitignore
src/diversity_capture.c src/diversity_capture.h` is empty (before this
record was added), and against `upstream/TEST` it is additions only (the
capture recorder, the Makefile DIVCAP block, `.gitignore`, `test/`, `tools/`,
`docs/`). `make -C test/diversity run` on the new `TEST` passes (the 5 known gaps of `known_gaps.h` reported, not counted).

**Branches that followed.** `feature/synth-sidetone`, `feature/rade-native`
and `feature/diversity-binaural` were rebased onto the new `TEST` the same
day (backup tags `backup/<branch>-pre-rebase-20261121`). The paired AGC on the
binaural branch (`wdsp/wcpAGCpair.c`) was re-expressed on the consolidated
WDSP and checked against it (`make -C test/binaural run`); that reconcile is
written up in the binaural branch's `docs/binaural/README.md`.

## 2026-12-22: re-sync onto `bdd7bd10` (no LC taken)

dl1ycf's eight commits since `c50a2115`: `27094aaf` (.gitignore), `cedc6c2b` (WDSP 2.2.0 `sbnr`),
`770d2824` "Towards WDSP auto-diversity", `faa16240` and `4a57ae5d` (`mox` → `isTransmitting`,
`radio_set_mox` → `radio_set_xmit`), `0b958653` (`wdsp/anull.c`, the same file as our LC-082 on
`devel/wdsp220`), `b641b82a` (server: both ADCs to maximum attenuation when a client leaves),
`bdd7bd10` "some DIVERSITY updates". The tooling commit was replayed on top; only `.gitignore`
conflicted (his removal of the manual PDF line kept).

**What his diversity commits change**
- The sample path goes through WDSP's diversity mixer: `rx_add_div_iq_samples(i0, q0, i1, q1)` (no
  receiver argument) fills RX1's `div0_input_buffer`/`div1_input_buffer`, and `xdivEXT()` mixes a whole
  receive buffer at a time. RX2 gets arm 1 unmixed only when its buffer size equals RX1's.
- `man_div_gain/phase` and `auto_div_gain/phase` are one pair, `div_gain`/`div_phase`. The engine's
  applied weight is private (`div_cos`/`div_sin`) and handed over with `rx_set_div_rot(norm, wr, wi)`,
  which scales both arms by `norm`.
- **The engine no longer slews its weight.** Old TEST eased the applied weight towards each estimate
  (`DIV_SLEW_FRAC`); now each estimate goes to the mixer as it is, and WDSP ramps from one value to the
  next. `test_rade` measures the difference: weight back to within 0.057 after a 5.1 s fade (0.033
  before), and 75 % of the way to the second station's answer after a changeover, against a pass mark
  of 75 % (86 % before). **Left failing**, not taken as a gap: whether it is heard is not measured.
- `DIV_WDSP_FLOOR` and `DIV_WDSP_NNR` take mode numbers 1 and 2, nothing uses them yet, and Sum, Null
  and Best become 3, 4 and 5. **The menu was not changed with them**: its rows are still Manual, Sum,
  Null, Best and it stores the row as the mode. So on `bdd7bd10` the row "Sum" selects 1 (the engine
  treats it as neither Sum nor Best and cancels, as Null), "Null" selects 2 (likewise), "Best" selects 3
  (Sum), and a props file saved with Sum loads as WDSP floor. Recorded as `GAP_MODE_NUMBERING`
  (`test_props`). Not ours to fix (the menu is his) and **not reported**: for now we follow TEST as it
  comes and mend what breaks on our side. Once the menu and the numbers agree again, a props file saved
  before the change needs its mode chosen once (here `00-1C-C0-A2-22-5C.props` holds 1, Sum). Our only
  use of the raw number, the ear WAV's name in `wav_name()` (binaural), is mended on
  `feature/diversity-binaural`.

**Harness changes** (in the tooling commit): the tests' stubs read `div_gain`/`div_phase` and keep the
applied weight in their own `auto_div_cos`/`auto_div_sin`, filled by a stub `rx_set_div_rot()`.
test/diversity: every test as before except `test_rade` (above); the props numbering shows as the new
known gap. Devtools and benches build; `test_capture` PASS.

## 2026-12-29: re-sync onto `1cd218bd` (no LC taken)

dl1ycf's seven commits since `bdd7bd10`: `81bc9b47`, `122a1da1` (auto diversity), `ff808280`,
`922b5099`, `66fc78e1` (NR4 and `libspecbleach` removed), `f9fd28d8` (auto diversity, `anull` in the
sample path, simulator noise), `1cd218bd` (small updates). The tooling commit replayed without conflict.

**What his commits change**
- **The Diversity Mode menu has six rows**, Manual, Floor, NNR, Sum, Null, Best, in step with the numbers
  again. `GAP_MODE_NUMBERING` is deleted and `test_props` now checks 0 to 5. A props file saved with the
  old menu still needs its mode chosen once.
- **Floor and NNR run WDSP's `anull`** (`xanullEXT()` in `rx_add_div_iq_samples()`, its weights handed to
  the mixer each buffer); our engine does not run in either. The `anull` instance is made with mode 0
  (`ANULL_MODE_FLOOR`) and nothing sets another, so **for now NNR does the same as Floor**. Its estimation
  band is fixed at 500 to 20000 Hz. `rx_set_bandpass()` and `rx_set_offset()` set its passband and shift
  for whichever receiver is being changed, so RX2's filter or CTUN offset can land in RX1's `anull`.
- **`diversity_auto_sample(c0, c1, n)` takes a whole receive buffer**, not one pair; the engine fills its
  blocks as before. `diversity_auto_stop()` now sets the fill pointers to NULL, while the receive thread
  checks them only once per buffer: a stop landing inside that loop would write through NULL. The loop is
  very short, and this is read from the code, not seen.
- Changing mode restarts the engine except between Sum and Null, so Sum or Null to Best and back starts
  the statistics afresh. An attenuator change or Invert applies its corrected weight at once.
- NR4 is gone (NR cycles 0 to 3); TCI's initial "last NR" is NR2. New actions: TX Monitor, VFO-, VFO+.

These are his and are not reported; we follow TEST as it comes.

**Harness changes** (in the tooling commit): `test/diversity/feed.h` feeds the engine one pair at a time
for the tests; `bench_cpu` hands it buffers of 1024 as the radio does, so its feeder figure is not
comparable with earlier ones. test/diversity: same result as on `bdd7bd10` in every suite, run side by
side, including `test_rade`'s changeover check, still failing at 75 % (above). `test_capture` PASS.
`make DIVCAP=1` builds. Not run on a radio.

**`feature/rade-native` followed the same day** (backup tag `backup/rade-native-pre-rebase-20261229`; it was still
on TEST `429229ca`, upstream `c50a2115`, so it takes the changes of 2026-12-22 as well). Conflicts and adaptations,
as already worked out for `devtest/everything`: the end-of-over hold in `radio_set_xmit()`, the keyer's tap handling on
`isTransmitting`, LC-084 picked ahead of LC-069, upstream's names in the RADE window, no `libspecbleach` in
`test/rade_native`. LC-085 is not needed (his menu is right again), nor LC-086's guard (the engine does not run in
Manual, Floor or NNR here). LC-087 (tracking centre on the dial) came in from `devtest/everything` through `TEST` the same day.
Checked: builds with RADE on (`DIVCAP=1`) and off; `test/diversity` all PASS, `test_rade` included; `test_capture`;
`test/rade_native` check and engine tests; librade `5f4b682` (`docs/rade/signal-paths.md` §9). Not run: the Reporter and
log viewer tests (their code did not change), and nothing on a radio.
