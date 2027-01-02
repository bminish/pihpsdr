# Local changes against dl1ycf/pihpsdr TEST

`TEST` on [bminish/pihpsdr](https://github.com/bminish/pihpsdr) tracks the `TEST` branch of [dl1ycf/pihpsdr](https://github.com/dl1ycf/pihpsdr) and carries a few local changes on top of it, mostly to auto diversity. This file is the front page of the register: what is still local, where the finished work is written up, and where the rules, decisions and open work are.

**Latest re-sync: 2026-12-29, onto `1cd218bd`** ([write-up](changes/upstream-reconcile.md#2026-12-29-re-sync-onto-1cd218bd-no-lc-taken)); LC-087 and LC-089 are the changes pending here, and LC-088 on `TEST`. LC and LT numbers are shared across the branches and the master register is this file on `devtest/everything`.

**Where we are (2026-12-29).** dl1ycf has taken our diversity series into `upstream/TEST` three times: `f05546e3` (2026-10-08, LC-001 to LC-047, one squashed commit), `07ae1f56` (2026-10-15, LC-048 to LC-058) and `30b327e2` (2026-10-27, LC-059 to LC-063). **57 changes are accepted** and no longer differ from upstream (two of them he made himself), 2 are deferred (LC-003, LC-004) and 1 is dropped (LC-022). `TEST` is `upstream/TEST` plus LC-087, LC-088 and LC-089, which are not upstream, plus one tooling commit: the capture recorder (`make DIVCAP=1`, ours and never going upstream), the test harness and tools, and these docs. **Numbering is shared across the branches:** LC-041 to LC-043 and LC-077 to LC-081 are on `feature/diversity-binaural`, LC-064 to LC-066 are the CW series, LC-069 to LC-076 are on `feature/rade-native`, and LC-082 to LC-086 belong to `devel/wdsp220` and `devtest/everything`.

## Outstanding work

Everything else in this file is done; this is what is left. Detail and the closed list: [changes/open-items.md](changes/open-items.md).

- **Needs the owner's OK or decision:** the on-screen check of the LC-059/LC-060 rows; E3, E4 and E5 with dl1ycf (no code yet).
- **To port from `feature/auto-diversity`** (each takes the next free LC): time-based slew, 0.5 s default averaging, the Carrier tooltip.
- **To measure or build:** the noise floor's CW items (Best's SNR, `DIV_CW_MIN_BINS`, 48 and 1536 kHz captures, attenuator calibration); CW floor and 0.2 s on marginal captures; a notch validation capture (LC-013); the open 24 Hz cases (Carrier, fast fades, other rates); the functional suite on the Pi; LC-061's seeds on captures.
- **Client/server (tracked, not fixed):** LC-003, LC-004, the radio dropping a client's settings, no menu refresh from a settings block.
- **Flagged for dl1ycf:** upstream text that still says ADC0/ADC1; no menu refresh on a mode change (cured by E5).

## Register

### Pending: local, not yet in upstream

| ID | Kind | Summary | Files | Depends on | Status |
|---|---|---|---|---|---|
| [LC-087](changes/lc-engine.md#lc-087) | Fix | Following the RX filter, the Carrier reference's search window (AM, SAM, CW) and the CW tone pick are centred on the dial (the pitch in CW), not the middle of the filter | diversity_auto.c, diversity_auto.h, rx_panadapter.c | — | Local. Not run on the radio |
| [LC-089](changes/lc-engine.md#lc-089) | Fix | WDSP: an equaliser point at 0 Hz no longer turns all RX or TX audio into NaN; piHPSDR's default profiles have one, and the Contest and DX profiles switch the TX equaliser on | wdsp/eq.c | — | On `TEST`. Not run on the radio |
| [LC-092](changes/lc-engine.md#lc-092) | Fix | WDSP: ANF or ANR already on when a channel starts with a Low Latency filter no longer gives a loud burst, and ANF notches afterwards | wdsp/anf.c, wdsp/anr.c | — | On every branch since 2027-01-02. From TAPR issue 12; drop it when a WDSP release has a fix. `test_lms_start` (LT-047). Not run on the radio |
| (no number) | Fix | WDSP's Floor and NNR: estimator 0's passband is RX1's filter plus the CTUN, RIT and CW offset, and RX2 no longer overwrites it. Interim: what is left is in `devel/wdsp220`'s open items | receiver.c | — | The code is upstream's, so for dl1ycf too. No test covers it. Not run on the radio |

LC-059 to LC-063 arrived in `30b327e2` (2026-10-27) and moved to [accepted.md](changes/accepted.md); how that was checked: [upstream-reconcile.md](changes/upstream-reconcile.md#2026-10-30-the-third-reconcile). The next change takes **LC-096**, the next tooling entry **LT-051** (numbering is shared with the experimental branches, see above).

### On this branch (`feature/diversity-binaural`), not on `TEST`

Numbering is shared across the branches (see above). None of these commits carries a `Local-Change:` trailer yet. Hashes as of 2026-12-29. The branch's own account, with the evidence: [binaural/README.md](binaural/README.md).

| ID | Kind | Summary | Commits | Write-up | Status |
|---|---|---|---|---|---|
| [LC-041](changes/lc-engine.md#lc-041) | New | The ear split's two AGCs share one gain, set by the stronger arm (`wdsp/wcpAGCpair.inc`, additive; re-derived for WDSP 2.20 in `864789db`) | `f891b9e4`, `911a30ac`, `e5e996a5`, `864789db` (WDSP 2.20) | lc-engine.md | Local (branch) |
| LC-042 | UI | Link AGC beside Level output; the rows below align with the top | `7ff7506a` | [lc-menu.md](changes/lc-menu.md) | Local (branch) |
| [LC-043](changes/lc-noise-floor.md#lc-043) | New | Balance ATT: the hotter arm's attenuator from the noise floor | `5100be66`, `4769e547` | lc-noise-floor.md | Local (branch) |
| LC-064 | New | The local CW side tone synthesised in the PipeWire output callback, off by default (from `feature/synth-sidetone`, without its quantum-128 commit) | `465e43be` to `fcaaafd8` | [synth-sidetone/README.md](synth-sidetone/README.md) | Local (branch); its own branch is the review copy |
| LC-065 | Fix | A short paddle tap is no longer lost while the keyer waits for TX (from `fix/keyer-lost-first-tap`) | `12cc7199` | commit message | Local (branch) |
| LC-077 | Fix | CW filter edits (cut, IF shift, IF width) no longer add the side tone offset again on every step; the split's second ear follows those edits and squelch | `bc29d640`, `7d48cc53` | [binaural/bug-cw-filter-edge-drift.md](binaural/bug-cw-filter-edge-drift.md) | Checked on the radio on `devtest/everything` (2026-11-11), not yet here |
| LC-078 | Fix | The general MUTE is a global flag over every receiver, including one that comes up later (the second ear); TCI's mute the same | `8512fb5b`, `b2f9a0f1`, `dda52c87` | [binaural/README.md](binaural/README.md) | Not checked on the radio |
| LC-079 | Fix | Balance ATT measures in Manual: the analysis thread is started for the measurement (it read a stale floor, or none) | `a31c5cbf` | [binaural/README.md](binaural/README.md) | Not checked on the radio |
| LC-080 | Fix | The split's teardown switches the second ear off while it is still fed (no more 100 ms WDSP timeouts, ~215 ms GTK stall, unflushed channel); diversity off takes the split down first | `aaa8e246` | [binaural/README.md](binaural/README.md) | Not checked on the radio |
| LC-081 | Fix | Unlinking the AGCs lets a waiting ear go instead of stalling for the rendezvous timeout; both ears submitted before either spectrum is drawn | `0f85d95a` | [binaural/README.md](binaural/README.md) | Unlink measured on the radio (debug build); `test/binaural` |
| LC-086 (part) | Fix | Our engine applies its weight only in Sum, Null and Best; run in Manual, Floor or NNR for Balance ATT or a capture it no longer overwrites the weight in use. The guard only: LC-086's WDSP mode and panel stay on `devtest/everything` | `697aed9f` | [binaural/README.md](binaural/README.md) | `test_modes_live`. Not run on the radio |
| [LC-091](changes/lc-rade.md#lc-091) | Fix | The RADE window on the panadapter (and LSB/USB in the menu) follows RX1's passband when our engine is not running: in WDSP's Floor and NNR it stayed on the USB side of an inverted RADE passband. Display only | this commit, from `0aba9f54` on `devel/wdsp220` | [lc-rade.md](changes/lc-rade.md#lc-091) | `test_rade`. Not run on the radio |

### Deferred and dropped

| ID | Kind | Summary | Files | Depends on | Status |
|---|---|---|---|---|---|
| [LC-003](changes/lc-settings.md#lc-003) | Fix | Client settings block starts from the settings in force | server_thread.c, diversity_menu.c | — | Deferred (client) |
| [LC-004](changes/lc-settings.md#lc-004) | Fix | Keep a client's Min coherence change | diversity_auto.c | (LC-003) | Deferred (client) |
| [LC-022](changes/lc-engine.md#lc-022) | Fix | Moving RX1's ADC restarts the statistics (the routing of arm 0 is upstream's, `5db64949`; the restart was not worth a change) | — | — | Dropped (2026-10-07) |

LC-003 and LC-004 are the client half of the settings work and wait on the client/server model (see Open items). LC-022's routing of arm 0 is his (`5db64949`); the restart it added was not worth a change.

### Accepted: in upstream

57 changes, from LC-001 to LC-063 (less the three on another branch and the dropped ones), grouped by topic with links to each write-up: **[changes/accepted.md](changes/accepted.md)**. LC-005 and LC-021 he made himself; LC-001 to LC-047 arrived in `f05546e3`, LC-048 to LC-058 in `07ae1f56` and LC-059 to LC-063 in `30b327e2`. How that was verified, what it left over, and the decisions that followed: [changes/upstream-reconcile.md](changes/upstream-reconcile.md).

## Where things are

| Document | What it holds |
|---|---|
| [changes/accepted.md](changes/accepted.md) | The 57 accepted changes, by topic, each linking to its write-up |
| [changes/upstream-reconcile.md](changes/upstream-reconcile.md) | The 2026-10-08, 2026-10-15 and 2026-10-30 reconciles: what upstream took, how it was checked, what is left, decisions |
| [changes/rules.md](changes/rules.md) | House rules: one change per commit, IDs, independence, fixups, what is never committed, ADC naming |
| [changes/git-workflow.md](changes/git-workflow.md) | Listing the series, re-syncing, cutting a PR branch, dependencies between changes |
| [changes/settled-decisions.md](changes/settled-decisions.md) | Design decisions not reopened without new evidence |
| [changes/ownership.md](changes/ownership.md) | Who owns the menu and the engine, and the engine reviewed against that (E1 to E8) |
| [changes/tooling.md](changes/tooling.md) | The local test and capture tooling (LT-NNN) and its known gaps |
| [changes/open-items.md](changes/open-items.md) | Outstanding work first, then what is closed; client/server faults, flagged items, Pi CPU, work to port |
| [changes/history.md](changes/history.md) | Dated log of re-syncs, landings and decisions |
| [menu-notes-dl1ycf.md](menu-notes-dl1ycf.md) | Pending matters for dl1ycf only (E3 to E5); the earlier notes are in [archive/](archive/) |
| [test-findings.md](test-findings.md) | Captures taken on `TEST` (T-001 onwards) |
| [diversity-measurements.md](diversity-measurements.md), [diversity-rade.md](diversity-rade.md) | Findings and the RADE design record from the feature branches |

The write-ups, one file per topic: [settings](changes/lc-settings.md), [menu](changes/lc-menu.md), [estimate and gate](changes/lc-gate.md), [RADE V1](changes/lc-rade.md), [CW](changes/lc-cw.md), [noise floor and Best](changes/lc-noise-floor.md), [engine, combiner and threads](changes/lc-engine.md), [averaging and bin width](changes/lc-averaging.md).

## Working rules, in brief

- **House rules.** One change, one commit, with a permanent `LC-NNN` ID (never a hash) in a `Local-Change:` trailer. Each commit builds alone and reverts from the tip. Fixes before behaviour changes. Only source is committed. Corrections are `LC-NNN fixup` commits. Tooling is `LT-NNN` and no LC depends on it. User-visible text says ADC1 and ADC2. Claude gets no copyright or credit in file contents; the commit trailers stay. Full rules: [changes/rules.md](changes/rules.md).
- **Settled decisions** (changed only by a capture that shows the rule failing; evidence in [changes/settled-decisions.md](changes/settled-decisions.md)):
  1. No hang or timeout in any reference: on RADE V1 a new lock replaces an old one; elsewhere the coherence gate decides and Averaging forgets.
  2. Hold a good weight through fades.
  3. No mechanisms for cases under 1 %.
  4. Averages age at the Averaging time whether or not a gate accepts the block.
- **Who owns what.** dl1ycf mostly takes `diversity_menu.c`; we take `diversity_auto.c`. The engine writes settings only at start-up or when a client takes the server's; it never writes a setting the menu can change or substitutes one, and mode-dependent settings are to move into `profiles.c`. Menu halves of our changes are kept minimal and written up for him: [changes/ownership.md](changes/ownership.md).
- **Git workflow.** Re-sync by rebasing onto `upstream/TEST` on a new branch, with the old `TEST` kept as a `backup/` tag, and force-push to the fork only with the owner's OK (the fork is `origin`; nothing is ever pushed to his repo). When he squashes our work, compare trees rather than commits. A PR branch is cut fresh from `upstream/TEST` with the fixups folded in: [changes/git-workflow.md](changes/git-workflow.md).

## Local tooling

The capture recorder (`make DIVCAP=1`), the unit tests under `test/diversity/`, and the replay and scoring tools (`run_ref`, `replay_rade`, `score_*.py`) are how a change is scored on recorded captures before it is kept. They carry `LT-NNN`, and no LC depends on them. **DIVCAP is ours and stays on `TEST` as an option; it is not going upstream.** It stays whole in our tree (the module `src/diversity_capture.[ch]`, the `Makefile` block, `.gitignore`, the `make DIVCAP=1` build) and comes out entirely only if and when `main` is cut. A `DIVCAP=1` build also has the old "Level output" tick, to switch the level normaliser off for comparison (LT-027; plain builds always level). His tree carries the recorder's hooks (the `#ifdef DIVERSITY_CAPTURE` blocks in `diversity_auto.c` and `diversity_menu.c`, which he took with our files) but neither the module nor the `Makefile` block, so `make DIVCAP=1` cannot work there; that is his tree's state, not something we send. A plain build of `TEST` is the same as a build of his.

## Open items

Listed at the top of this page under **Outstanding work**. The detail, and what is closed (the stand-down, the Resolution menu, the Pi 5 rerun, LC-059 to LC-063), is in [changes/open-items.md](changes/open-items.md).

## History

The dated log of re-syncs, landings and decisions is [changes/history.md](changes/history.md).
