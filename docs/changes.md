# Local changes against dl1ycf/pihpsdr TEST

`TEST` on [bminish/pihpsdr](https://github.com/bminish/pihpsdr) tracks the `TEST` branch of [dl1ycf/pihpsdr](https://github.com/dl1ycf/pihpsdr) and carries a few local changes on top of it, mostly to auto diversity. This file is the front page of the register: what is still local, where the finished work is written up, and where the rules, decisions and open work are.

**Latest re-sync: 2026-12-29.** `TEST` is on upstream `1cd218bd` and this branch is rebuilt on it ([write-up](archive/diversity/changes/upstream-reconcile.md#2026-12-29-re-sync-onto-1cd218bd-no-lc-taken)). LC and LT numbers are shared across the branches; the master register is this file on `devtest/everything`.

**Where we are (2026-12-29).** dl1ycf has taken our diversity series into `upstream/TEST` three times: `f05546e3` (2026-10-08, LC-001 to LC-047, one squashed commit), `07ae1f56` (2026-10-15, LC-048 to LC-058) and `30b327e2` (2026-10-27, LC-059 to LC-063). **57 changes are accepted** and no longer differ from upstream (two of them he made himself), 2 are deferred (LC-003, LC-004) and 1 is dropped (LC-022). `TEST` is `upstream/TEST` plus LC-087, LC-088 and LC-089, which are not upstream, plus one tooling commit: the capture recorder (`make DIVCAP=1`, ours and never going upstream), the test harness and tools, and these docs. **Numbering is shared across the branches:** LC-041 to LC-043 and LC-077 to LC-081 are on `feature/diversity-binaural`, LC-064 to LC-066 are the CW series, LC-069 to LC-076 are on `feature/rade-native`, and LC-082 to LC-086 belong to `devel/wdsp220` and `devtest/everything`. This branch holds the master copy of the register.

## Outstanding work

Everything else in this file is done; this is what is left. Detail and the closed list: [changes/open-items.md](changes/open-items.md).

- **Needs the owner's OK or decision:** the on-screen check of the LC-059/LC-060 rows; E3, E4 and E5 with dl1ycf (no code yet).
- **To port from `feature/auto-diversity`** (each takes the next free LC): 0.5 s default averaging, the Carrier tooltip. The time-based slew is written as LC-069, to be listened to first.
- **To measure or build:** the noise floor's CW items (Best's SNR, `DIV_CW_MIN_BINS`, 48 and 1536 kHz captures, attenuator calibration); CW floor and 0.2 s on marginal captures; a notch validation capture (LC-013); the open 24 Hz cases (Carrier, fast fades, other rates); the functional suite on the Pi; LC-061's seeds on captures.
- **Client/server (tracked, not fixed):** LC-003, LC-004, the radio dropping a client's settings, no menu refresh from a settings block.
- **Flagged for dl1ycf:** upstream text that still says ADC0/ADC1; no menu refresh on a mode change (cured by E5).

## Register

### Pending: local, not yet in upstream

| ID | Kind | Summary | Files | Depends on | Status |
|---|---|---|---|---|---|
| [LC-087](archive/diversity/changes/lc-engine.md#lc-087) | Fix | Following the RX filter, the Carrier reference's search window (AM, SAM, CW) and the CW tone pick are centred on the dial (the pitch in CW), not the middle of the filter | diversity_auto.c, diversity_auto.h, rx_panadapter.c | — | On `TEST`. Not run on the radio |
| [LC-088](archive/diversity/changes/lc-engine.md#lc-088) | Fix | A mode change between a group set to Floor or NNR and one set to Sum, Null or Best starts or stops our engine (it left it off, with the weight frozen) | diversity_auto.c, radio.h | — | Here through `TEST`. Not run on the radio |
| [LC-089](archive/diversity/changes/lc-engine.md#lc-089) | Fix | WDSP: an equaliser point at 0 Hz no longer turns all RX or TX audio into NaN; piHPSDR's default profiles have one, and the Contest and DX profiles switch the TX equaliser on | wdsp/eq.c | — | On `TEST`. Not run on the radio |
| [LC-092](archive/diversity/changes/lc-engine.md#lc-092) | Fix | WDSP: ANF or ANR already on when a channel starts with a Low Latency filter no longer gives a loud burst, and ANF notches afterwards | wdsp/anf.c, wdsp/anr.c | — | On every branch since 2027-01-02. From TAPR issue 12; drop it when a WDSP release has a fix. `test_lms_start` (LT-047). Not run on the radio |

LC-059 to LC-063 arrived in `30b327e2` (2026-10-27) and moved to [accepted.md](archive/diversity/changes/accepted.md); how that was checked: [upstream-reconcile.md](archive/diversity/changes/upstream-reconcile.md#2026-10-30-the-third-reconcile).

On `devel/wdsp220` (WDSP 2.20 work, plan in [wdsp220-plan.md](wdsp220-plan.md)):

| ID | Kind | Summary | Commit | Notes | Tested |
|---|---|---|---|---|---|
| LC-082 | WDSP | TAPR's `anull.c` (2.20 Adaptive Null Estimator) added unmodified; upstream's import had `anull.h` and calls from `div.c` but not the file | `d16e4b70` (dropped at the 2026-12-22 rebase) | **Upstream**: dl1ycf added the same file, byte for byte, in `0b958653` (2026-12-19); devel now uses his | `test_anull` (LT-041) |
| LC-083 | Feature | **WDSP Null** development console (estimator 1; upstream's Floor and NNR rows run 0): WDSP 2.20's estimator as a weight source beside our engine (Guide §8.7.6), every mode (Floor, Passband, Passband NNR, Combine) and every tunable and readout; one button in the Diversity menu | `ee0ac203`, `6011b0f8`, `7a2044d0`, `b30d806f`, `acc4e1e5` (live record beside a capture, LT-044; best bin shown as a coherence), `b21b71a9` (capture in Manual; Combine on the status line); on `devtest/everything` `a7aa9810` (the null under the ear split: Sum/Diff = null / anti-null) | Devel only, **no plan to ship** (console and side-by-side windows are test tools, not for TEST or upstream), see [wdsp220-plan.md](wdsp220-plan.md#step-5-expose-the-estimator-lc-083-on-console-built-see-as-built) | `test_wdsp_null` (LT-043) |
| LC-084 | Engine | The applied weight eased towards each answer again, `DIV_SLEW_FRAC` (0.15) per block, one step after Invert or a Hold release (`div_jump`): upstream TEST `770d2824` removed it when the weight went to WDSP's mixer, whose ramp is one receive buffer | `38fffe77` | On `devel/wdsp220`; worth 35 to 45 RADE frames on `234624`/`165826`, nothing on four others ([wdsp220-bench.md](wdsp220-bench.md#weight-smoothing-upstream-test-770d2824-removed-it-2026-12-22)); not offered upstream (we follow TEST, see [upstream-reconcile.md](archive/diversity/changes/upstream-reconcile.md)) | `test_rade` changeover 86 % (75 % without); `run_ref`+`score_rade` |
| LC-085 | Fix | Diversity menu: the Mode rows mapped to the modes by name, while upstream's rows and numbers were out of step (`770d2824`) | `c1c86ef9` (old devtest) | **Dropped 2026-12-29**: upstream `1cd218bd`'s rows match its numbers. `tools/props_div_mode_renumber.py` is kept for props saved before `770d2824` | `test_props` pins 0 to 6 |
| LC-086 | Fix | Diversity menu: **WDSP is a mode**, the row after Best (`DIV_WDSP` = 6; until 2026-12-29 upstream's then empty `DIV_WDSP_FLOOR` slot). Its controls are a panel of the Diversity menu; there is no separate window or on/off. WDSP Null runs exactly in mode WDSP with diversity on (`wdsp_null_follow_mode()`), beside upstream's own Floor and NNR rows. Our engine applies only in Sum, Null and Best: since `770d2824`, run in Manual for Balance ATT or a capture, it overwrote the manual weight | `0c836035`; the no-apply guard in `697aed9f` | Row and panel: **`devtest/everything` only**. The guard is also on `feature/diversity-binaural`; `TEST` and `feature/rade-native` never run the engine outside Sum, Null and Best | `test_wdsp_null`, `test_modes_live`, `test_modal` 7, `test_split_path`. Not run on the radio |

The next change takes **LC-096**, the next tooling entry **LT-052** (numbering is shared with the experimental branches, see above).

### Pending: on `feature/rade-native`, for `TEST` as a patch

RADE V2 as a second RADE reference, side by side with V1 (decided 2026-10-22). Built and pushed on `feature/rade-native`; **not on `TEST`**. Six changes and one tooling item, written up in [lc-rade.md](changes/lc-rade.md#rade-v2) and, with the evidence, in [diversity-radeV2-cp.md](diversity-radeV2-cp.md). The commits do not carry `Local-Change:` trailers yet: they are added when the series is cut for `TEST`, as the IDs are permanent and the hashes are not.

| ID | Kind | Summary | Files | Depends on | Status |
|---|---|---|---|---|---|
| [LC-070](changes/lc-rade.md#lc-070) | Behaviour | RADE on: a request for a mode other than DIGU or DIGL leaves RADE first; the diversity RADE reference follows the waveform on air (V1 or V2) without changing the menu's setting; a second call of the RADE or Diversity menu closes it (RADE's window stays sticky otherwise) | vfo.c, diversity_auto.c, diversity_auto.h, rx_panadapter.c, new_menu.c, new_menu.h, rade_native_menu.c, rade_native_menu.h | LC-073 | Local (branch) |
| [LC-076](changes/lc-rade.md#lc-076) | Behaviour | Entering RADE sets the diversity reference to the matching correlator (V1 or V2, and on a V1/V2 switch while on a RADE reference); the operator can choose anything else afterwards. On a first run with no saved diversity settings Averaging is nudged to 1.5 s. Replaces LC-070's effective reference | diversity_auto.c, diversity_auto.h, diversity_menu.c, diversity_menu.h, rade_native_menu.c, rx_panadapter.c | LC-070, LC-073 | Local (branch). `diversity_menu.c` is dl1ycf's |
| [LC-071](changes/lc-rade.md#lc-071) | Cleanup | `DIV_REF_IS_RADE()` and `DIV_REF_LAST` in place of the tests for RADE V1 that meant "a RADE reference"; the correlator start, stop and reset go through `div_rade_start/stop/reset()`. No behaviour change | diversity_auto.c, diversity_auto.h | — | Local (branch) |
| [LC-072](changes/lc-rade.md#lc-072) | New | The RADE V2 correlator: detects and locks on the cyclic prefix (lag 128, period 160), issues a weight from the prefix-gated cross-correlation (the unit co-phase direction as built; the noise-weighted weight since LC-075) and publishes per-arm figures for the log. Standalone, nothing calls it | rade_v2_correlator.c, rade_v2_correlator.h, Makefile | — | Local (branch) |
| [LC-073](changes/lc-rade.md#lc-073) | New | `DIV_REF_RADE_V2` (reference 5) in the engine: the RADE block runs either correlator and copies V2's status into the `rade_corr_*` variables; start follows the reference; log lines for lock, loss and tracking | diversity_auto.c, diversity_auto.h, Makefile | LC-071, LC-072 | Local (branch) |
| [LC-074](changes/lc-rade.md#lc-074) | UI | The "Measure on" row, the RADE-wide menu cases through `DIV_REF_IS_RADE()`, the status line, and the panadapter overlay for V2's band. In `diversity_menu.c`, which is dl1ycf's | diversity_menu.c, rx_panadapter.c | LC-073 | Local (branch) |
| [LC-075](changes/lc-rade.md#lc-075) | Behaviour | RADE V2 Sum applies the noise-weighted (maximal-ratio) weight, `conj(h1/h0) N0/N1`, gain capped at 4, in place of the unit co-phase direction; Null keeps the unit direction. No new setting. Decoded aux above the live unit weight on 5 of 5 captures on 40 m (+0.004 to +0.113) and above the unit weight replayed on both 60 m captures (+0.017, +0.022) | rade_v2_correlator.c, rade_v2_correlator.h, diversity_auto.c | LC-072, LC-073 | Local (branch) |
| [LC-090](changes/lc-rade.md#lc-090) | Fix | The V2 weight's phase no longer turns with the station's frequency offset (about 6 degrees per Hz): one cross term had the offset doubled, not removed. **Goes with LC-072 wherever that goes**: `TEST`, `devel/wdsp220` and dl1ycf | rade_v2_correlator.c | LC-072 | Local (branch). Not run on the radio |
| [LC-091](changes/lc-rade.md#lc-091) | Fix | The RADE window on the panadapter (and LSB/USB in the menu) follows RX1's passband when our engine is not running: in WDSP's Floor and NNR it stayed on the USB side of an inverted RADE passband. Display only | diversity_auto.c, diversity_auto.h | none | Local (branch). Not run on the radio |
| [LC-095](changes/lc-rade.md#lc-095) | Fix | RADE V2: a decoder whose input changes source (the ear split up or down) starts afresh, in place of up to 15 s of garbage in lock; the SYNC line names its decoder | rade_native.c, rade_native_menu.c | the two-antenna decoder (`devtest/Joker`) | Local (`devtest/Joker`). Not run on the radio |
| [LC-093](changes/lc-rade.md#lc-093) | Fix | RADE Reporter: each station listed once, the message is what is in the box, blue for receive-only stations and ourselves, the window can be raised | tools/rade-reporter |
| [LC-094](changes/lc-rade.md#lc-094) | Improvement | RADE log viewer: one window, faster, short names above the graphs | tools/rade-logview |

**Numbering (2026-11-11).** LC-064 to LC-066 are the CW series (the synthesised side tone and the two keyer fixes, from `feature/cw-synth-sidetone`; they went upstream under those numbers). The RADE V2 series was LC-064 to LC-068 until now and is renumbered LC-071 to LC-075 (064 to 071, 065 to 072, 066 to 073, 067 to 074, 068 to 075); old commit messages and the archive keep the old numbers.

Taken in this order. LC-071 can go alone; LC-072 can go alone; LC-073 without LC-074 is a reference the operator cannot select; LC-075 needs LC-072 and LC-073. LC-090 is a fix to LC-072: fold it in at the cut, never send LC-072 without it. The settings command does not change: `DIV_REFS` is 8 and V2 has no slot of its own, as V1. Tooling for them is LT-038.

LC-059 and LC-060 are independent. LC-063 follows LC-062. The capture format is bumped to 5 for both (LT-033) so the existing captures replay as recorded; `reset_diversity_props.py` (LT-034) clears the diversity settings from a props file for the one-time break and for testing as a new user.


### Pending: time-based slew, written on `feature/rade-native`, for `TEST`

| ID | Kind | Summary | Files | Depends on | Status |
|---|---|---|---|---|---|
| [LC-069](changes/lc-slew.md#lc-069) | Behaviour | The Window, CW, FSK/Digital and Carrier references slew the applied weight with a 0.15 s time constant in place of 0.15 of the distance per block (Finding 48); the RADE references keep the per-block fraction. At or above the shipped slew in 14 of 14 cells on seven captures: 0 to 0.2 dB on five, +0.4 to +0.9 dB on one, +1.4 dB on one that opens in dead air. Not listened to | diversity_auto.c LC-069 now sits on LC-084 and needs it: the slew it changes is the one LC-084 puts back. Numbered after LC-075 because LC-071 to LC-075 are taken on this branch; it does not depend on them and goes to `TEST` first if the series is cut that way.

### On `feature/diversity-binaural`, not on `TEST`

Numbering is shared across the branches (see above). None of these commits carries a `Local-Change:` trailer yet. Hashes as of 2026-12-29. The branch's own account, with the evidence: [binaural/README.md](binaural/README.md).

| ID | Kind | Summary | Commits | Write-up | Status |
|---|---|---|---|---|---|
| [LC-041](archive/diversity/changes/lc-engine.md#lc-041) | New | The ear split's two AGCs share one gain, set by the stronger arm (`wdsp/wcpAGCpair.inc`, additive; re-derived for WDSP 2.20 in `864789db`) | `f891b9e4`, `911a30ac`, `e5e996a5`, `864789db` (WDSP 2.20) | lc-engine.md | Local (branch) |
| LC-042 | UI | Link AGC beside Level output; the rows below align with the top | `7ff7506a` | [lc-menu.md](archive/diversity/changes/lc-menu.md) | Local (branch) |
| [LC-043](archive/diversity/changes/lc-noise-floor.md#lc-043) | New | Balance ATT: the hotter arm's attenuator from the noise floor | `5100be66`, `4769e547` | lc-noise-floor.md | Local (branch) |
| LC-064 | New | The local CW side tone synthesised in the PipeWire output callback, off by default (from `feature/synth-sidetone`, without its quantum-128 commit) | `465e43be` to `fcaaafd8` | [synth-sidetone/README.md](synth-sidetone/README.md) | Local (branch); its own branch is the review copy |
| LC-065 | Fix | A short paddle tap is no longer lost while the keyer waits for TX (from `fix/keyer-lost-first-tap`) | `12cc7199` | commit message | Local (branch) |
| LC-077 | Fix | CW filter edits (cut, IF shift, IF width) no longer add the side tone offset again on every step; the split's second ear follows those edits and squelch | `bc29d640`, `7d48cc53` | [binaural/bug-cw-filter-edge-drift.md](binaural/bug-cw-filter-edge-drift.md) | Checked on the radio on `devtest/everything` (2026-11-11), not yet here |
| LC-078 | Fix | The general MUTE is a global flag over every receiver, including one that comes up later (the second ear); TCI's mute the same | `8512fb5b`, `b2f9a0f1`, `dda52c87` | [binaural/README.md](binaural/README.md) | Not checked on the radio |
| LC-079 | Fix | Balance ATT measures in Manual: the analysis thread is started for the measurement (it read a stale floor, or none) | `a31c5cbf` | [binaural/README.md](binaural/README.md) | Not checked on the radio |
| LC-080 | Fix | The split's teardown switches the second ear off while it is still fed (no more 100 ms WDSP timeouts, ~215 ms GTK stall, unflushed channel); diversity off takes the split down first | `aaa8e246` | [binaural/README.md](binaural/README.md) | Not checked on the radio |
| LC-081 | Fix | Unlinking the AGCs lets a waiting ear go instead of stalling for the rendezvous timeout; both ears submitted before either spectrum is drawn | `0f85d95a` | [binaural/README.md](binaural/README.md) | Unlink measured on the radio (debug build); `test/binaural` |
| LC-086 (part) | Fix | Our engine applies its weight only in Sum, Null and Best; run in Manual, Floor or NNR for Balance ATT or a capture it no longer overwrites the weight in use. The guard only: LC-086's WDSP mode and panel stay on `devtest/everything` | `697aed9f` | [binaural/README.md](binaural/README.md) | `test_modes_live`. Not run on the radio |

### Deferred and dropped

| ID | Kind | Summary | Files | Depends on | Status |
|---|---|---|---|---|---|
| [LC-003](archive/diversity/changes/lc-settings.md#lc-003) | Fix | Client settings block starts from the settings in force | server_thread.c, diversity_menu.c | — | Deferred (client) |
| [LC-004](archive/diversity/changes/lc-settings.md#lc-004) | Fix | Keep a client's Min coherence change | diversity_auto.c | (LC-003) | Deferred (client) |
| [LC-022](archive/diversity/changes/lc-engine.md#lc-022) | Fix | Moving RX1's ADC restarts the statistics (the routing of arm 0 is upstream's, `5db64949`; the restart was not worth a change) | — | — | Dropped (2026-10-07) |

LC-003 and LC-004 are the client half of the settings work and wait on the client/server model (see Open items). LC-022's routing of arm 0 is his (`5db64949`); the restart it added was not worth a change.

### Accepted: in upstream

57 changes, from LC-001 to LC-063 (less the three on another branch and the dropped ones), grouped by topic with links to each write-up: **[changes/accepted.md](archive/diversity/changes/accepted.md)**. LC-005 and LC-021 he made himself; LC-001 to LC-047 arrived in `f05546e3`, LC-048 to LC-058 in `07ae1f56` and LC-059 to LC-063 in `30b327e2`. How that was verified, what it left over, and the decisions that followed: [changes/upstream-reconcile.md](archive/diversity/changes/upstream-reconcile.md).

## Where things are

| Document | What it holds |
|---|---|
| [changes/accepted.md](archive/diversity/changes/accepted.md) | The 57 accepted changes, by topic, each linking to its write-up |
| [changes/upstream-reconcile.md](archive/diversity/changes/upstream-reconcile.md) | The 2026-10-08, 2026-10-15 and 2026-10-30 reconciles: what upstream took, how it was checked, what is left, decisions |
| [changes/rules.md](archive/diversity/changes/rules.md) | House rules: one change per commit, IDs, independence, fixups, what is never committed, ADC naming |
| [changes/git-workflow.md](archive/diversity/changes/git-workflow.md) | Listing the series, re-syncing, cutting a PR branch, dependencies between changes |
| [changes/settled-decisions.md](changes/settled-decisions.md) | Design decisions not reopened without new evidence |
| [changes/ownership.md](archive/diversity/changes/ownership.md) | Who owns the menu and the engine, and the engine reviewed against that (E1 to E8) |
| [changes/tooling.md](changes/tooling.md) | The local test and capture tooling (LT-NNN) and its known gaps |
| [changes/open-items.md](changes/open-items.md) | Outstanding work first, then what is closed; client/server faults, flagged items, Pi CPU, work to port |
| [changes/history.md](changes/history.md) | Dated log of re-syncs, landings and decisions |
| [menu-notes-dl1ycf.md](menu-notes-dl1ycf.md) | Pending matters for dl1ycf only (E3 to E5); the earlier notes are in [archive/](archive/) |
| [test-findings.md](test-findings.md) | Captures taken on `TEST` (T-001 onwards) |
| [diversity-measurements.md](archive/diversity/diversity-measurements.md), [diversity-rade.md](diversity-rade.md) | Findings and the RADE design record from the feature branches |

The write-ups, one file per topic: [settings](archive/diversity/changes/lc-settings.md), [menu](archive/diversity/changes/lc-menu.md), [estimate and gate](archive/diversity/changes/lc-gate.md), [RADE V1](changes/lc-rade.md), [CW](archive/diversity/changes/lc-cw.md), [noise floor and Best](archive/diversity/changes/lc-noise-floor.md), [engine, combiner and threads](archive/diversity/changes/lc-engine.md), [averaging and bin width](archive/diversity/changes/lc-averaging.md).

## Working rules, in brief

- **House rules.** One change, one commit, with a permanent `LC-NNN` ID (never a hash) in a `Local-Change:` trailer. Each commit builds alone and reverts from the tip. Fixes before behaviour changes. Only source is committed. Corrections are `LC-NNN fixup` commits. Tooling is `LT-NNN` and no LC depends on it. User-visible text says ADC1 and ADC2. Claude gets no copyright or credit in file contents; the commit trailers stay. Full rules: [changes/rules.md](archive/diversity/changes/rules.md).
- **Settled decisions** (changed only by a capture that shows the rule failing; evidence in [changes/settled-decisions.md](changes/settled-decisions.md)):
  1. No hang or timeout in any reference: on RADE V1 a new lock replaces an old one; elsewhere the coherence gate decides and Averaging forgets.
  2. Hold a good weight through fades.
  3. No mechanisms for cases under 1 %.
  4. Averages age at the Averaging time whether or not a gate accepts the block.
- **Who owns what.** dl1ycf mostly takes `diversity_menu.c`; we take `diversity_auto.c`. The engine writes settings only at start-up or when a client takes the server's; it never writes a setting the menu can change or substitutes one, and mode-dependent settings are to move into `profiles.c`. Menu halves of our changes are kept minimal and written up for him: [changes/ownership.md](archive/diversity/changes/ownership.md).
- **Git workflow.** Re-sync by rebasing onto `upstream/TEST` on a new branch, with the old `TEST` kept as a `backup/` tag, and force-push to the fork only with the owner's OK (the fork is `origin`; nothing is ever pushed to his repo). When he squashes our work, compare trees rather than commits. A PR branch is cut fresh from `upstream/TEST` with the fixups folded in: [changes/git-workflow.md](archive/diversity/changes/git-workflow.md).

## Local tooling

The capture recorder (`make DIVCAP=1`), the unit tests under `test/diversity/`, and the replay and scoring tools (`run_ref`, `replay_rade`, `score_*.py`) are how a change is scored on recorded captures before it is kept. They carry `LT-NNN`, and no LC depends on them. **DIVCAP is ours and stays on `TEST` as an option; it is not going upstream.** It stays whole in our tree (the module `src/diversity_capture.[ch]`, the `Makefile` block, `.gitignore`, the `make DIVCAP=1` build) and comes out entirely only if and when `main` is cut. A `DIVCAP=1` build also has the old "Level output" tick, to switch the level normaliser off for comparison (LT-027; plain builds always level). His tree carries the recorder's hooks (the `#ifdef DIVERSITY_CAPTURE` blocks in `diversity_auto.c` and `diversity_menu.c`, which he took with our files) but neither the module nor the `Makefile` block, so `make DIVCAP=1` cannot work there; that is his tree's state, not something we send. A plain build of `TEST` is the same as a build of his.

## Open items

Listed at the top of this page under **Outstanding work**. The detail, and what is closed (the stand-down, the Resolution menu, the Pi 5 rerun, LC-059 to LC-063), is in [changes/open-items.md](changes/open-items.md).

## History

The dated log of re-syncs, landings and decisions is [changes/history.md](changes/history.md).
