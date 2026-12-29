# Since WDSP 2.20: what was done, and what the operator needs to test

Written 2026-12-18, brought up to date 2026-12-29. Covers the work from upstream's WDSP 2.20 import
(`c50a2115`, 2026-12-16) on, on every branch, and the on-air tests it leaves, in a suggested order.
Detail lives in the documents linked from each line; this page is the overview. **Nothing below has
been on air yet** unless it says so.

## Where the branches are

`TEST` is on upstream `1cd218bd` (2026-12-29), and the branches below are rebased onto it except
`feature/synth-sidetone`. All are on origin and gitea; old tips are kept as `backup/` tags on both.

| Branch | What it is |
|---|---|
| `TEST` | upstream/TEST with WDSP 2.20, LC-087 to LC-089, plus our tooling and docs |
| `devel/wdsp220` | TEST + the WDSP Null console and LC-084. **Devel only, no plan to ship** |
| `feature/rade-native` | TEST + native RADE V1/V2 |
| `feature/synth-sidetone` | the synthesised CW side tone series, as a review copy; still on the TEST of 2026-12-16 |
| `feature/diversity-binaural` | TEST + the ear split, with the paired AGC ported to 2.20; also carries the side tone |
| `devtest/everything` | all of it in one build, the one to test with |

## What was done

**TEST, re-synced (2026-12-16).** Our tooling commit replayed onto upstream's three new commits:
WDSP 2.20 (`c50a2115`), the PureSignal menu's SetPK spin button (`f4272a88`), and the fix for the
"free" RX/TX profiles not being stored (`93b25b99`). Builds clean; `test/diversity` unchanged (43
PASS, the 4 known gaps).

**devel/wdsp220: WDSP 2.20's diversity nulling, exposed for testing.**
- LC-082: TAPR's `anull.c` (the Adaptive Null Estimator), which dl1ycf's import left out. He has
  added the same file since, so ours is dropped. `test_anull` (LT-041) checks it at 48 to 384 kHz; `wdsp_null_ids.h` is checked
  against `anull.h` at compile time (48 constants).
- Offline comparison with our engine on the existing captures, floor mode only, WDSP defaults
  ([wdsp220-bench.md](wdsp220-bench.md)):
  - wideband: its Combine beat the better arm by +0.58 dB (mean) and our Sum by +0.29 dB;
  - RADE V1: below our correlator;
  - CW: level with us.
  Passband and NNR modes are not benchmarked yet.
- LC-083, the **WDSP Null console** (Diversity menu → **WDSP Null...**; on devtest/everything,
  since LC-086, the Mode row **WDSP** with the controls in the menu itself):
  - all three modes (Floor, Passband, Passband NNR), plus Combine;
  - every tunable and every readout, with warnings.
  It runs beside our engine, which keeps being fed, so switching back finds it current. The
  Diversity menu and the console are separate windows that stay open side by side.
  `test_wdsp_null` (LT-043) checks the mix, the passband mapping in USB and CWU, Copy to manual,
  flushes and re-enable against the real library.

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
- It went in as one commit before the series, `864789db`: `wcpAGCpair.inc`, included by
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

## The devtest/everything build (rebuilt 2026-12-29 on upstream TEST `1cd218bd`)

`devel/wdsp220` with `feature/rade-native` and `feature/diversity-binaural` merged in, then the work only this
branch has (see [branches.md](branches.md)). librade is rade_c `5f4b682`. One binary has the WDSP Null controls,
native RADE, the ear split with Link AGC, the synth side tone, the keyer fixes, the TCI diversity commands, the MIDI
fix and LC-089. Because it knows every feature's settings, it does not drop any: stay on it for testing.

**What the operator finds different from older builds:**
- **The Mode rows are upstream's six, plus WDSP last:** Manual, Floor, NNR, Sum, Null, Best, WDSP. Floor and NNR are
  dl1ycf's own (WDSP's estimator with fixed settings; NNR does the same as Floor for now). WDSP is our WDSP Null with
  every setting (LC-086): its controls appear in the Diversity menu when the mode is chosen, and it runs only in that
  mode. The two use separate estimators, so they can be compared by changing the row.
- **WDSP is stored as 6.** A props file saved with WDSP selected on a build of 2026-12-22 to 28 comes up in Floor:
  choose WDSP again. Props saved before upstream's `770d2824` have older mode numbers; `tools/props_div_mode_renumber.py --old`
  converts **a copy** (never `../bin-pihpsdr`'s own, which older builds read).
- **Our engine changes the weight only in Sum, Null and Best.** It still runs in the other modes for Balance ATT and
  captures; before, a Balance ATT in Manual overwrote the manual gain and phase.
- **The Carrier and CW search is centred on the dial** (LC-087), however lopsided the filter; the panadapter overlay
  shows the same window.
- **The ear split under WDSP Null:** with Sum/Diff the left ear is the null and the right ear the anti-null; Raw gives
  the two antennas as they are.
- **TCI's `diversity_gain`/`diversity_phase`** report the setting in Manual and the applied weight in the auto modes.
- **Smoothing:** the wideband references ease the weight with a time constant (LC-069), RADE per block (LC-084); scored
  in [wdsp220-bench.md](wdsp220-bench.md#weight-smoothing-upstream-test-770d2824-removed-it-2026-12-22).
- NR4 is gone (upstream).

**Host tests on this build** (`make DIVCAP=1`; also a plain build without RADE): `test/diversity` all PASS,
`test_rade`'s changeover check included (LC-084), `test_wdsp_null` and `test_anull`; `test_modal` over all 49 moves
between the seven modes; `test_capture`; `test/binaural`, `test_split_path` with WDSP Null as a seventh mode;
`test/rade_native` with `loss_check.sh`, the V1 text interop and the V2 text test; `test/breakin`; `test/sidetone`; the
log viewer tests. After LC-089: `test/wdsp`. The Reporter tests were not run. **Not run on a radio.**

The two rebuilds of 2026-12-22, with what each merge had to adapt, are in this file's history before 2026-12-29; everything
listed there for the feature branches went into their own rebases. Old tips: tags `backup/devtest-everything-20261222`,
`-pre-rebuild-20261222b` and `-pre-rebase-20261229`.

## Linked AGC on WDSP 2.20: what we can and cannot do

**What it is.** WDSP has no linked or stereo AGC, in 2.20 or before. Ours is a patch inside WDSP:
the two RXA channels of the ear split meet once per buffer, and both apply the gain the stronger
ear calls for, so the left/right level difference (the thing the ear split is for) survives the
AGC. Since 2.20 the patch is `wdsp/wcpAGCpair.inc`, included at the end of `wcpAGC.c`
(`864789db`).

**What we can do.**
- Use it as before: Link AGC on the ear split, in all three split modes, now on 2.20. Its steps
  are 2.20's AGC loop, token for token, so the true-peak detector and the new hang and fixed-gain
  rules apply to the linked ears too.
- Use it with the WDSP Null console on this branch: Sum/Diff under Link AGC gives null and
  anti-null at one gain, so you hear how deep the null is, not two separately levelled ears.
- Keep it current at each WDSP update: re-derive the three steps from the new loop and run
  `test/binaural`, as was done for 2.20. A private header (the original plan) would cost more:
  2.20's struct and `tp_peak()` are private to `wcpAGC.c`.

**What we cannot do, or not without new work.**
- **Ship it in stock WDSP.** It lives inside TAPR's AGC. dl1ycf takes WDSP from TAPR as it is, so
  it can only reach his tree through TAPR. Until then it stays on our branches.
- **Link anything but the split's two ears.** The rendezvous pairs two channels that run at the
  same rate and buffer size, fed by the same sample stream. Ordinary diversity has one channel, so
  there's nothing to link. Dual RX (two independent receivers, usually on two frequencies) shouldn't
  share a gain anyway.
- **Link on a client.** The remote audio path carries one mono stream per receiver, so there is no
  second ear (client/server is deferred anyway).
- **Link under RADE.** RADE switches the split off: it decodes receiver 1 as one signal.
- **Get it without patching WDSP.** Stock 2.20 does give a near miss: read one ear's gain meter
  (`RXA_AGC_GAIN`) and set the other ear to fixed gain at that value. But that lags a buffer
  behind and steps once per buffer, where the AGC moves per sample. Its pumping and clicks on
  fast fades are **not measured**, and it is not built.
- **Claim it works on air on 2.20.** The ported pair passes `test/binaural`. But the split of
  `fexchange0` into submit and collect, which it relies on, runs only in the radio, and nothing has
  been listened to on 2.20 yet. That is blocker 3.1 below.
- Still open from before: tearing the split down while transmitting ends in a WDSP timeout (LC-080
  open item).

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

Grouped by build, so each binary is built once; on `devtest/everything` all groups run on one
build (see above). **[BLOCKER]** marks a test that blocks further work
where it says; the rest can wait or run in any order within their group. Captures are taken from
the desktop, as always, and recorded in `test-findings.md` under the next T number (T-039 on).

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
   - In the WDSP Null console, turn the null on in Floor mode (on devtest/everything: Mode row WDSP, then Floor).
   - Go through every rate from 48 to 384 kHz, then retune and change the rate.
   - Pass: coherence 1.000, multiplier −1 (180°), delay 0 µs, sync events 0, on P1 and P2.
   If this fails, nothing else about the null can be trusted.
4. **Console smoke test.** (On devtest/everything there is no separate window: check instead that the controls appear
   when the Mode is WDSP and go when it is not, and Copy to manual.)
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

### 2. feature/rade-native build (`make clean && make -j16 DIVCAP=1`; librade `5f4b682` is already built)

1. **[BLOCKER: rade-native work, and keeping `5f4b682` as the pin] RADE V1 and V2 on air with rade_c
   `5f4b682`.** Receive (decode, sync, SNR, callsign / EOO), transmit both waveforms, and the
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

- **Synth side tone, not measured yet:** a real paddle, other speeds and bands.
  The test sender's PTT fault (`tools/cwlat`) was fixed on 2026-11-09 and PTT mode measured since.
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
