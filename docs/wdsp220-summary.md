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
- LC-083, the **WDSP Null console** (Diversity menu → **WDSP Null...**; on devtest/everything,
  since LC-086, the Mode row **WDSP** with the controls in the menu itself):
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

## devtest/everything rebuilt on upstream TEST `1cd218bd` (2026-12-29, third rebuild)

Base: `devel/wdsp220` `fa59cb3e` plus its harness fix `7b83571b` (on `TEST` `ec931c02` = upstream
`1cd218bd`, LC-087, LC-088, our tooling); `feature/rade-native` `4403cb9d` and
`feature/diversity-binaural` `a99703b4` merged (after an "ours" merge recording TEST `91848681`, which
binaural sits on, as superseded); then the devtest-only work picked again, and devel's last docs commit
`017d0697` merged. librade is rade_c `5f4b682`. Old tip: tag `backup/devtest-everything-pre-rebase-20261229`.
The feature branches are on the new TEST themselves this time, so little had to be adapted in the merges.
The section below describes the build before this one; its hashes are that build's.

**What changes for the operator:**
- **The Mode rows are upstream's six, plus WDSP last:** Manual, Floor, NNR, Sum, Null, Best, WDSP.
  Floor and NNR are dl1ycf's own (WDSP's estimator with fixed settings; NNR does the same as Floor for
  now). WDSP is our WDSP Null with every setting, as before. They run separate estimators, so the two can be
  compared by changing the row. Only one makes the mix at a time.
- **WDSP is stored as 6, not 1.** A props file saved with WDSP selected on the last build comes up in
  Floor: choose WDSP again. None of the files in this checkout has it.
- **LC-085 is dropped:** upstream's rows and numbers are in step again.
- NR4 is gone (upstream).

**Adapted here**

| Where | Change |
|---|---|
| binaural merge | `rx_div_analyse()` leaves upstream's estimator alone while WDSP Null makes the mix; `div_floor_on_demand()` before the V1 / V2 correlator |
| LC-086 (`0c836035`) | `DIV_WDSP` is a mode number of its own (6) at the end of upstream's list; Floor and NNR keep upstream's panel |
| `props_div_mode_renumber.py` | 1, 2 and 3 are all valid new values now, so an old file needs `--old` |
| dropped | LC-085 (`c1c86ef9`), LC-087's own commit (in `TEST`), `2a7bcc66` (on the feature branches now) |

**Host tests on this build** (`make DIVCAP=1`; also a plain build without RADE): `test/diversity` all PASS,
`test_rade`'s changeover check included (LC-084), `test_wdsp_null` and `test_anull`; `test_modal` over all 49 moves
between the seven modes, by mode group and by settings; `test_capture`; `test/binaural`, `test_split_path` with WDSP
Null as a seventh mode; `test/rade_native` with `loss_check.sh`, the V1 text interop and the V2 text test;
`test/breakin`; `test/sidetone`; the log viewer tests. The Reporter tests were not run (its code is `feature/rade-native`'s,
unchanged). **Not run on a radio.**

**Found while looking for WDSP fixes, and fixed the same day (LC-089):** with the built-in Contest and DX TX
profiles every TX sample from WDSP was NaN, from an equaliser point left at 0 Hz: [wdsp220-plan.md](wdsp220-plan.md#wdsp-fixes-since-220-looked-up-2026-12-29).

## devtest/everything rebuilt on upstream TEST `bdd7bd10` (2026-12-22, second rebuild)

Base: `devel/wdsp220` `5390f2a1` (TEST `b19c0bfb` = upstream `bdd7bd10` + our tooling), then an
"ours" merge recording old TEST `429229ca` as superseded (no file changes; it lets the feature
merges see only their own work), then `feature/rade-native` and `feature/diversity-binaural` merged
(they still sit on old TEST, so the merges carry the adaptation), then the devtest-only work picked
again. librade is rade_c `9d7a950` (built by `tools/rade/build_rade.sh`; the change since `aae32b9`
is Opus's `config.h` included everywhere, float weights kept; `aae32b9`'s build kept beside it as
`third_party/rade_c-build-aae32b9`). Old tip: tag `backup/devtest-everything-pre-rebuild-20261222b`.

**What changes for the operator:**
- **The menu's Sum, Null and Best work again** (LC-085, `c1c86ef9`): upstream's `770d2824` renumbered the
  modes and its menu stored the row as the mode, so every Sum or Null cancelled and Best gave Sum.
  Here the rows map by name to upstream's new numbers. The props files in this checkout were
  converted once (`tools/props_div_mode_renumber.py`, backups `*.bak-divmode`); **convert a copy of
  the canonical props before using it here**, never `../bin-pihpsdr`'s own (older builds read it).
- **WDSP is a Diversity mode** (LC-086, `30b628d6`): the Mode rows are Manual, Sum, Null, WDSP, Best.
  Choosing WDSP shows the WDSP Null controls in the Diversity menu, where our engine's controls
  were, and turns WDSP Null on; any other mode, or Enable off, turns it off. There is no separate
  WDSP Null window or on/off any more, so it can't be left running under Sum, Null or Best.
  Our engine still runs in Manual and WDSP for Balance ATT and captures, but it no longer changes
  the weight there: before, a Balance ATT in Manual overwrote the manual gain and phase.
  Not yet tried on the radio.
- **The Carrier and CW tracking centre is the dial** (LC-087, `21ab19c3`): with Follow RX Filter ticked,
  AM and SAM search around the dial frequency and CW favours the note at the pitch, however lopsided
  the filter. Before, both centred on the middle of the filter, which a filter cut more on one side
  moved off the signal. The panadapter overlay shows the same window. Not yet tried on the radio.
- **TCI's `diversity_gain`/`diversity_phase`** now report upstream's single pair: the setting in
  Manual, the applied weight in the auto modes (so clients see it move while the engine tracks).
- **Smoothing:** our engine eases its weight as before (rade-native's time-based slew for the
  wideband references, the per-block fraction for RADE; LC-084 on `devel/wdsp220` is the same for
  RADE). Scored on RADE captures in [wdsp220-bench.md](wdsp220-bench.md#weight-smoothing-upstream-test-770d2824-removed-it-2026-12-22).

**Local changes made in this rebuild, and where each has to go next**

| Where | Change | Has to go to |
|---|---|---|
| rade-native merge | `diversity_auto.c`: the time-based slew on upstream's `div_cos`/`div_sin` (meets LC-084) | `feature/rade-native` at its rebase |
| rade-native merge | `radio.c`: the RADE end-of-over hold moved into `radio_set_xmit()`, `isTransmitting`; `iambic.c`: the tap / TX-off logic on `isTransmitting`, `radio_set_xmit` | `feature/rade-native` |
| rade-native merge | `rade_native_menu.c`: `radio_is_transmitting()` → `isTransmitting`, `radio_set_mox` → `radio_set_xmit`; the settings dump's weight from `div_gain`/`div_phase` (the engine's weight is private now), "man_div:" line → "div:"; `pipewire.c`, `transmitter.c`, the V2 log line likewise | `feature/rade-native` (`pipewire.c` also synth-sidetone, binaural) |
| binaural merge | **The ear split on upstream's buffered path**: `rx_add_div_iq_samples()` latches the split per buffer and then feeds each ear a sample at a time (WDSP's mixer not run); Sum/Diff's terms from the rotation last given to the mixer (`div_rot`, kept by `rx_set_div_rot()`/`rx_set_div_ngp()`, normaliser included); Raw: RX1 arm 0, RX2 arm 1 | `feature/diversity-binaural` (the core of its rebase) |
| binaural merge | Protocols: binaural's per-sample RX2 feed dropped, upstream feeds RX2 from `div1` per buffer (`div_rx1_takes_raw()` now unused); `radio.c`: its weight globals and `radio_calc_div_params()` dropped, props keys `diversity_split`, `_split_bal`, `_agc_link` kept beside upstream's (no more `diversity_cos`/`_sin`); Manual live weight from `div_gain`/`div_phase`; `div_floor_on_demand()` before the V1/V2 correlator; `diversity_menu.c` `isTransmitting` | `feature/diversity-binaural` |
| TCI pick | `d625c8a3` re-expressed on upstream's `tci.c` renames (`last_xmit`, `tci_send_xmit`, `tci_clearxmit_timer`, ...); `div_gain`/`div_phase`; `TCI_PROTOCOL.md` says what the pair means now | devtest only |
| CW pick | the `CWT` probes on `radio_set_xmit`, `isTransmitting` | devtest only |
| new | `test/breakin` shims on upstream's names | devtest only |
| new | devtools link `menu_stubs.c` (rade-native's engine calls the menu; `replay_rade`, `run_ref`, `auto_replay` did not link on the old devtest either) and `ear_record.c` for `test_capture`; `auto_replay` on the `rx_set_div_rot()` stub | `feature/rade-native` (menu stubs), binaural (ear_record) |
| WDSP Null pick | `dc6a504d` re-expressed: WDSP Null's terms in the split's Sum/Diff case (now `0a46d2bc`) | devtest only (LC-083 is devel only) |
| seen, not ours | upstream's `gpio.c:180` and `soapy_protocol.c:668` still use `mox` (not compiled here: GPIO off, no Soapy) | nothing; upstream's |
| LC-085 | the Mode rows mapped by name to upstream's numbers; props converter (`c1c86ef9`) | `feature/diversity-binaural`, `feature/rade-native`, `devel/wdsp220` (every branch on new TEST) |
| LC-086 | WDSP as a Mode row with its panel in the Diversity menu; WDSP Null follows the mode; the engine applies only in Sum/Null/Best (`30b628d6`) | the no-apply guard: every branch on new TEST; the WDSP row and panel: `devel/wdsp220` (where LC-083 is) |
| LC-087 | Carrier/CW tracking centre on the dial, not the filter middle (`21ab19c3`) | every branch with our engine, TEST included |
| not done | `feature/synth-sidetone` is not rebased (still old TEST; its code arrives via binaural) | `feature/synth-sidetone` |

**Host tests on this build** (`make clean && make -j16 DIVCAP=1`, only the two `tci.c` warnings):
`test/diversity` 104 PASS and the known gaps (`test_rade`'s changeover 86 %, `test_wdsp_null`
including the live record); devtools build, `test_capture` PASS; `test/binaural` all passed (linked
difference 0, unlinked 0.94, worst unlink 4.8 ms under load); `test/rade_native` all + check, 72
ok, on librade `9d7a950`; `test/breakin` all scenarios; `test_sidetone`, `test_sidetone_idle`.
**Not run on a radio**, the ear split's new place in the sample path above all.

## devtest/everything: one build for all of it (2026-12-22, first rebuild)

`devtest/everything` was rebuilt on top of `devel/wdsp220`: `feature/rade-native` and
`feature/diversity-binaural` merged in, then the work only its old copy had (see
[branches.md](branches.md)). So one binary now has the WDSP Null console, native RADE on rade_c
`aae32b9`, the ear split with Link AGC on the 2.20 port, the synth side tone, the keyer fixes, the
TCI diversity commands and the MIDI fix.
- **Settings stop being lost**, since this build knows every feature's settings. Start it from
  the canonical props (`../bin-pihpsdr`, Dec 15), and stay on it.
- **The tests below can all be run on it**, in the same order, without rebuilding between groups.
  Build: `make clean && make -j16 DIVCAP=1` (RADE on, from `make.config.pihpsdr`). The per-branch
  builds are only needed if something fails here and has to be narrowed down.
- New where the two features meet: **WDSP Null under the ear split** (`dc6a504d`). With the null on
  and the split on Sum/Diff, the left ear is the null and the right ear the anti-null; Raw gives
  the two antennas as they are. See "Linked AGC" below. Host tests pass; not run on a radio.
- Host tests on the rebuilt branch, all passing:
  - `test/diversity`: 97 PASS and the known gaps, as `devel/wdsp220`. The auto-phasing figures are
    rade-native's (its slew and RADE V2 work), the same as on that branch.
  - `test/binaural`: linked difference 0, unlinked ratio 0.94, worst unlink 2.1 ms under load.
  - `test/rade_native check`: 72 ok. It needs the untracked fixture and `rade_decode_iq` built
    first (open item).
  - `test/breakin`: all scenarios.
  - `test_sidetone`, `test_sidetone_idle`.

## Linked AGC on WDSP 2.20: what we can and cannot do

**What it is.** WDSP has no linked or stereo AGC, in 2.20 or before. Ours is a patch inside WDSP:
the two RXA channels of the ear split meet once per buffer, and both apply the gain the stronger
ear calls for, so the left/right level difference (the thing the ear split is for) survives the
AGC. Since 2.20 the patch is `wdsp/wcpAGCpair.inc`, included at the end of `wcpAGC.c`
(`c3b24101`).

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
