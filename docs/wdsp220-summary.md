# Since WDSP 2.20: what was done, and what the operator needs to test

Written 2026-12-18. Covers the work from upstream's WDSP 2.20 import (`c50a2115`, 2026-12-16) to
now, on every branch, and the on-air tests it leaves, in a suggested order. Detail lives in the
documents linked from each line; this page is the overview. **Nothing below has been on air yet**
unless it says so.

## Where the branches are

All five sit on `TEST` `429229ca` (upstream `c50a2115` + our one tooling commit) and are on origin
and gitea at the same commit. Each old tip is kept as a `backup/<branch>-…-2026121x` tag on both.

| Branch | Tip | What it is |
|---|---|---|
| `TEST` | `429229ca` | upstream/TEST with WDSP 2.20, plus our tooling and docs |
| `devel/wdsp220` | this commit | TEST + TAPR's `anull.c` + the WDSP Null console. **Devel only, no plan to ship** |
| `feature/rade-native` | `600aa384` | TEST + native RADE V1/V2, built against rade_c `aae32b9` |
| `feature/synth-sidetone` | `c8c209f0` | TEST + the synthesised CW side tone series |
| `feature/diversity-binaural` | `e3080f64` | TEST + the ear split, with the paired AGC ported to 2.20; also carries the synth-sidetone series |

## What was done

**TEST, re-synced (2026-12-16).** Our tooling commit replayed onto upstream's three new commits:
WDSP 2.20 (`c50a2115`), the PureSignal menu's SetPK spin button (`f4272a88`), and the fix for the
"free" RX/TX profiles not being stored (`93b25b99`). Builds clean; `test/diversity` unchanged (43
PASS, the 4 known gaps).

**devel/wdsp220: WDSP 2.20's diversity nulling, exposed for testing.**
- LC-082: TAPR's `anull.c` (the Adaptive Null Estimator), which dl1ycf's import left out, added
  unmodified. `test_anull` (LT-041) checks it at 48 to 384 kHz; `wdsp_null_ids.h` is checked
  against `anull.h` at compile time (48 constants).
- Offline comparison with our engine on the existing captures, floor mode only, WDSP defaults
  ([wdsp220-bench.md](wdsp220-bench.md)):
  - wideband: its Combine beat the better arm by +0.58 dB (mean) and our Sum by +0.29 dB;
  - RADE V1: below our correlator;
  - CW: level with us.
  Passband and NNR modes are not benchmarked yet.
- LC-083, the **WDSP Null console** (Diversity menu → **WDSP Null...**):
  - all three modes (Floor, Passband, Passband NNR), plus Combine;
  - every tunable and every readout, with warnings.
  It runs beside our engine, which keeps being fed, so switching back finds it current. The
  Diversity menu and the console are separate windows that stay open side by side.
  `test_wdsp_null` (LT-043) checks the mix, the passband mapping in USB and CWU, Copy to manual,
  flushes and re-enable against the real library.
- The dl1ycf note ([wdsp220-notes-dl1ycf.md](wdsp220-notes-dl1ycf.md)) is still a draft, not sent.

**feature/rade-native.**
- Rebased onto TEST, 147 commits, no conflicts.
- Four commits that existed only on gitea (Dec 15) brought in: the rade_c `28d4483` pin, which was
  checked on air on 2026-12-15, its kiss_fft fix, and the Reporter version fix.
- Built against rade_c's latest, `aae32b9` (Opus 1.6.1). Offline, it decodes the same as `23c3746`
  on all 98 RADE captures: the same sync time, SNR and EOO callsigns. The whole decode is 2.3× (V2)
  and 1.6× (V1) faster on the desktop.
- New `librade_ab.py`, plus separate build folders, for trying the next rade_c update the same way.
  Detail in that branch's `docs/rade/signal-paths.md` §9.

**feature/synth-sidetone.** Rebased onto TEST, 8 commits, no conflicts; sidetone tests pass.

**feature/diversity-binaural: the paired AGC ported to WDSP 2.20** (plan step 3).
- 2.20 made the AGC's struct private, added a true-peak detector and rewrote `fexchange0`, so the
  ears' shared-AGC patch was re-derived, not re-applied.
- It went in as one commit before the series, `c3b24101`: `wcpAGCpair.inc`, included by
  `wcpAGC.c`. The pair's steps match 2.20's AGC loop token for token.
- `test/binaural` numbers are unchanged from 2026-11-21 (linked difference 0, unlinked ratio 0.94).
  Unlinking with an ear waiting takes 0.6 ms.
- The split of `fexchange0` into submit and collect runs only in the radio, so it is untested.
  Detail in that branch's `docs/binaural/README.md`, "Reconcile with TEST, 2026-12-17".

**Housekeeping.**
- The desktop's settings (MIDI map, CW macros, filters, the other radios' files, Protocol 1 and
  SoapySDR discovery) were found stale in this checkout. The Dec 15 values from `../bin-pihpsdr`
  were merged in; the old files are kept as `*.props.bak-20261216`.
- gitea is now treated as ours: honest history there, and docs that match the code.

## Before any test: one settings file, several builds

Every branch runs from the same directory and reads the same `<MAC>.props`. piHPSDR writes back
only the settings it knows, so **a build that lacks a feature drops that feature's settings when it
saves**:
- the devel/wdsp220 and binaural builds drop `rade_native.*` (callsign, drive, mic trim);
- the RADE, synth-sidetone and binaural builds drop WDSP Null's settings;
- the devel/wdsp220 and RADE builds drop the synth side tone tick (`cw_sidetone_synth`);
- every build but binaural drops the ear split's settings (`diversity_split*`, `diversity_agc_link`).

**It also blanks MIDI mappings and toolbar buttons that point at a missing feature**: they are
saved as NONE. This has already happened once. Between 2026-12-16 and 2026-12-18 a devel/wdsp220
run did all of this:
- set the RADE MIDI entry and the RADE toolbar button to NONE;
- dropped the RADE callsign and the 2.5 dB mic trim;
- turned the synth side tone tick off.

**The canonical settings are the 2026-12-15 files in `../bin-pihpsdr`.** The radio's file here was
restored from them on 2026-12-18; the damaged state is kept in `../props-backups/20261218-2054/`.
Every build loses something (each lacks some other branch's feature), so either:
- run each branch's build from its own directory, with its own copy of the canonical files; or
- restore this directory's files from `../bin-pihpsdr` after each session on another build.

## Operator tests, in the suggested order

Grouped by build, so each binary is built once. **[BLOCKER]** marks a test that blocks further work
where it says; the rest can wait or run in any order within their group. Captures are taken from
the desktop, as always, and recorded in `test-findings.md` under the next T number (T-036 on).

### 1. devel/wdsp220 build (`make clean && make -j16 DIVCAP=1`)

With WDSP Null off this build is TEST plus code that does nothing, because the estimator is
created on first use. So it also serves as the TEST baseline, and no separate TEST build is needed.

1. **[BLOCKER: everything] Settings and radio basics on WDSP 2.20.** The MIDI map, TCI, CW macros
   and filters are as you had them. RX in each mode you use, SSB and CW transmit, and **PureSignal**
   (2.20 changed it, and upstream changed its SetPK control). Every branch sits on this base.
2. **Diversity baseline: our engine on 2.20.** A quick listen with Sum, Best and Null on the
   references you use. 2.20 changed NNR/`nnet`, `emnr`, the channel and buffer code, and resampling.
   This is the yardstick for everything in 1.4 to 1.8. **Should be treated as a blocker** for
   them.
3. **[BLOCKER: all estimator results] Sync check (plan §6 test A).**
   - Set both DDCs to ADC1 on the same frequency.
   - In the WDSP Null console, turn the null on in Floor mode.
   - Go through every rate from 48 to 384 kHz, then retune and change the rate.
   - Pass: coherence 1.000, multiplier −1 (180°), delay 0 µs, sync events 0, on P1 and P2.
   If this fails, nothing else about the null can be trusted.
4. **Console smoke test.**
   - The dialog opens beside the Diversity menu and both update.
   - Closing one leaves the other open.
   - Copy to manual sets the manual gain and phase.
   - Diversity off shows the warning.
   - **Caution:** close both windows before restarting the radio from the menus. Their staying
     open through a radio restart is not checked yet.
5. Floor mode on a known local hash (test B): how fast it nulls after a band change, and the
   "Nulling −N dB" figure against our engine on the same signal (take a capture).
6. Passband mode with Acquire between overs (test C), then Passband NNR on SSB (test D).
7. CW with the estimator on 200–3000 Hz (test E); data modes and RADE V2 with the null as the
   weight source (test F). On RADE V2, watch for false lock on CW, SSB and tune carriers.
8. Combine on fading DX (test G), and AM / MW (test H): exploratory, no pass line yet.

The Pi (plan test D, dropped frames) is **[BLOCKER: offering NNR on the Pi]** only. Desktop work
does not wait for it.

### 2. feature/rade-native build (`make clean && make -j16 DIVCAP=1`; librade `aae32b9` is already built)

1. **[BLOCKER: rade-native work, and keeping `aae32b9` as the pin] RADE V1 and V2 on air with rade_c
   `aae32b9`.** Receive (decode, sync, SNR, callsign / EOO), transmit both waveforms, and the
   Reporter as you use it. If anything is worse than on Dec 15, go back with
   `RADE_REV=28d4483 tools/rade/build_rade.sh`; that version is known good on air.
2. The V2 tuning indicator (TUNE UP / TUNE DOWN with no lock): built 2026-11-21, never evaluated.
3. Items the branch's docs list as "not run on a radio", which the Dec 15 session may already have
   covered. Confirm or tick:
   - the TX stage guards while RADE transmit is on (CFC, leveler and phase rotator kept off);
   - the drive and centre rule on entering RADE;
   - the GTK side of the air-test harness.

### 3. feature/diversity-binaural build (`make clean && make -j16 DIVCAP=1`)

1. **[BLOCKER: binaural work, and any move of it toward TEST] The ear split with Link AGC on**, on
   the 2.20 port.
   - Both ears level together, with no stalls or dropouts.
   - Link and unlink several times while listening.
   - Switch the split off, then Diversity off (the LC-080 teardown).
   - Make an ear recording (WAV button) for `ears.py`. That is the measurement that replaces
     "sounds fine".
2. The three fixes not yet checked on any radio:
   - LC-078: MUTE silences both ears, including an ear that starts after MUTE;
   - LC-079: Balance ATT in Manual;
   - LC-080: split teardown with no stall.
   Also LC-077 (CW filter edges don't drift), which was checked on `devtest/everything` but not on
   this branch.
3. Synth side tone regression, which this branch carries too:
   - "Synth sidetone" ticked and unticked;
   - the first element after TX start is not lost.
   No need to test it separately on `feature/synth-sidetone`, which has the same code.

### 4. Older open items, after the above

- **Synth side tone, not measured yet:** a real paddle, Iambic A, other speeds and bands.
  **[BLOCKER: PTT-mode CW timing tests]:** the test sender's PTT fault (`tools/cwlat`) has to be
  fixed first. It isn't a fault in piHPSDR.
- **RADE V2 start weight (T-030):** parked until there are more captures.
- **Weak wideband digital:** Window and averaging untested (measurements #16): needs a capture.
- Client/server: deferred, as everywhere.

## Not operator work: what I can run meanwhile

These run in parallel with the tests above and don't need the radio:
- passband and NNR benchmarks on the existing captures (`anull_ref --mode passband|nnr`, plus
  `--acquire`);
- `score_level`;
- scoring the 11 RADE V2 captures;
- the estimator's CPU on the Pi (`pi_bench`);
- `wdsp_div_replay` for plan §5b.

Results of 1.5 to 1.8 will be compared against them.
