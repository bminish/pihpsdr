# Binaural diversity on TEST (`feature/diversity-binaural`)

This branch is `TEST` plus the diversity ear split (binaural presentation of
the two diversity arms), ported from `history/diversity/binaural` (was `feature/diversity-binaural`). It is
rebased onto `TEST` as a short series on top, the way `TEST` itself follows
`upstream/TEST`. Work here is meant to reach `TEST` later, in stages.

Two rules differ from `TEST` (see `docs/archive/diversity/changes/rules.md` and
`docs/archive/diversity/changes/ownership.md` for the rest, which still apply):

- **Client/server must work here.** On `TEST` it is tracked but not fixed
  (`docs/changes/open-items.md`). Here it is the next piece of work, after
  the local ear split works.
- **`diversity_menu.c` may be changed freely.** On `TEST` it is left to
  dl1ycf.

`history/diversity/binaural` (was `feature/diversity-binaural`) is kept unchanged as the reference.

## The series so far

| Commit | What |
|---|---|
| `60337bed` | The ear split, ported from binaural `2a6bafb6..b0e57819` onto TEST's shapes (manual/auto weights, LC-022 arm swap, LC-030 Level output, parallel RX slew-down, one menu row) |
| `ec094ae6` | The second ear follows RX1's CTUN, RIT and CW BFO shift (binaural carried this inside its CW commit `6027208a`; the port missed it) |
| `142b4094` | The split's teardown waits for the second ear to stop (TEST's `rx_off()` honours its wait argument; binaural's did not). The wait never completed until `aaa8e246` (LC-080): the feed had already stopped |
| ~~`0fd92651`~~ | PipeWire output declared as FL/FR, not MONO/MONO+1. **Dropped 2026-11-21:** upstream fixed it the same way in `02dcb49c` |
| `db412d4a` | The ears' input blocks are realigned on the receive thread, not the GTK thread |
| `38bfd7f7`, `7b516962` | Tooling: the ear recorder and `ears.py` (below) |
| `f891b9e4`, `911a30ac` | One AGC gain for both ears under the split, and a menu toggle for it (the paired AGC, LC-041) |
| `e5e996a5` | The paired AGC moves into its own file (`wdsp/wcpAGCpair.c` then, `wcpAGCpair.inc` since WDSP 2.20; additive: `wcpAGC.c` keeps two one-line hooks); the **stronger** arm sets the gain, not the average; link and unlink ordered so the feeding mode and the WDSP link never disagree (leaving binaural had hung); the AGC slider sends only the gain and applies at most every 50 ms |
| `5100be66`, `4769e547` | "Balance ATT" button: one press, once, from the noise floor (LC-043); the floor on every reference |
| `bc29d640`, `7d48cc53` (LC-077; from `devtest/everything` `e81d13c2`, `85337413`) | **CW filter edge drift fixed** (every filter cut / IF shift / IF width step in CWU or CWL moved the passband by one sidetone offset, always the same way; `filter.c`), and the second ear **follows RX0's incremental filter edits and squelch** (`rx_split_follow_edges()`), which it used to miss, so the edits acted on arm 0's ear only. See [bug-cw-filter-edge-drift.md](bug-cw-filter-edge-drift.md). Checked on the radio on `devtest/everything` 2026-11-11; not yet on this branch |
| `8512fb5b`, `b2f9a0f1`, `dda52c87` (LC-078; from `devtest/everything` `1c2bf4e3`, `ee3aa707`) | **The general MUTE silences every receiver**, including one that comes up later: it is a global flag (`mute_all`) honoured in `rx_process_buffer()`, and TCI's mute does the same (`radio_set_mute_all()` in `radio.c`; since the 2026-12-07 rebase onto dl1ycf's reworked `tci.c` it answers the asking client only, see [TCI_PROTOCOL.md §10](../TCI_PROTOCOL.md)). Before, MUTE toggled only the active receiver, and under the split the second ear ignores its own mute, so MUTE silenced arm 0's ear only. MUTE_RX1 / MUTE_RX2 unchanged. Not yet checked on the radio on this branch |
| `a31c5cbf` (LC-079), `aaa8e246` (LC-080) | **Balance ATT works in Manual**: the analysis thread that measures the floor is started for the measurement (it read a stale floor, or none). **Split teardown keeps feeding the second ear until its channel is off** (`div_split_down()`): it used to stop the feed first, so the switch-off and an `RXASetNC()` each waited out WDSP's 100 ms timeout (~215 ms GTK stall per teardown, measured with the debug counters) and the channel was never flushed. Diversity going off takes the split down before arm 1 stops arriving. Not yet checked on the radio |
| `12cc7199`; `465e43be` to `fcaaafd8` (LC-065, LC-064) | Brought in from the CW branches, unchanged: **`fix/keyer-lost-first-tap`** (`6b30ca42`, LC-065: a short paddle tap is no longer lost while the keyer waits for TX) and **`feature/synth-sidetone`** (`ef178099..286cb808`, LC-064: the CW side tone synthesised in the PipeWire output callback, off by default, CW menu "Synth sidetone"; its start-of-TX fix; `test/sidetone`, `tools/cwlat`). **Not** its optional PipeWire playback quantum 128 commit (`6ee27fb2`): this branch keeps upstream's 256. Their write-ups are [../synth-sidetone/README.md](../synth-sidetone/README.md) and the commits; that README still calls the tap fix a separate branch, which here it is not. `docs/changes.md` stays this branch's (the sidetone branch's own version of it was left out) |
| `0f85d95a` (LC-081) | **Unlinking no longer stalls for the rendezvous timeout**: a linked ear waiting for its partner holds its csDSP, and the unlink held the partner's, so 4 of ~30 unlinks in the first debug-counter run froze the GTK thread and both ears for 87-100 ms; the unlink now lets any waiter go (it runs that block alone) before taking either lock (0.0-0.9 ms over 35 unlinks on the radio, debug build). **Both ears are submitted to WDSP before either spectrum is drawn**, so a panadapter redraw no longer sits between them. `test/binaural` checks an unlink with one ear waiting and 500 toggles under load (old code: 80 and 100 ms, fails). Measured with a local counters build (`debug/binaural-agc-counters`, not pushed), now retired. Not pursued (decided 2026-11-21): the ears' WDSP channels run some whole number of input blocks apart (k x 5.33 ms at 192 kHz), which sets the remaining rendezvous wait; aligning them was judged not worth its risk (it does not change what is heard: each channel's output delay is fixed from its own flush) |

### Reconcile with TEST, 2026-12-29 (upstream `1cd218bd`)

Rebased onto `TEST` `91848681` (dl1ycf's work up to `1cd218bd`, and LC-087);
old tip kept as tag `backup/diversity-binaural-pre-rebase-20261229`. What
changed upstream: `docs/archive/diversity/changes/upstream-reconcile.md`, 2026-12-29.

- **The split now sits beside WDSP's mixer.** Upstream collects the raw pair
  into buffers and mixes once per buffer (`xdivEXT()`), with one weight
  shared by our engine and the sliders. With the split off that path runs
  unchanged. With it on, the ears are fed sample by sample as before, the
  pair is collected alongside, and `rx_div_analyse()` does the once-a-buffer
  work: our engine's analysis, or WDSP's estimator in Floor and NNR. Sum L /
  Difference R uses the weight last handed to the mixer; WDSP's own slewing
  of that weight is not applied to the ears.
- **Floor and NNR work under the split**, and have their own WAV names
  (`div-wdsp-floor`, `div-wdsp-nnr`). NNR does the same as Floor for now, as
  on `TEST`.
- **Our engine applies nothing outside Sum, Null and Best** (the guard of
  LC-086, from `devtest/everything`). It also runs in Manual, Floor and NNR
  for Balance ATT and captures, and with one shared weight it would
  overwrite the sliders' or WDSP's. The start, restart and mode-change tests
  use the same `div_mode_is_engine()`.
- **Not every commit of the series builds on its own** this time; the tip
  does.
- **What was checked.** `make` and `make DIVCAP=1`. `test/binaural`: the new
  `test_split_path` compiles the sample path out of `receiver.c` and checks
  it in all six modes across changes of the split (every pair offered to the
  engine once and in order, each ear's content, the silence after a
  transmission); the paired AGC as before (linked difference 0, unlinked
  ratio 0.94, worst unlink 0.6 ms). `test_modes_live` checks that nothing is
  applied in Manual, Floor and NNR. The rest of `test/diversity`,
  `test_capture` and `test/sidetone` pass, except `test_rade`'s changeover
  check, which fails at 75 % as on `TEST`. **Not run on a radio.**

### Reconcile with TEST, 2026-12-17 (upstream `c50a2115`, WDSP 2.20)

Rebased onto `TEST` `429229ca` (48 commits; old tip kept as tag
`backup/diversity-binaural-pre-rebase-20261217`, gitea's older tip as
`backup/diversity-binaural-gitea-20261217`).

- **The paired AGC re-derived for WDSP 2.20, as one commit before the
  series** (`864789db`). WDSP 2.20 made the AGC's struct private to
  `wcpAGC.c`, added a true-peak detector, made hang need a hang time and
  ran fixed-gain mode through the delay line, and rewrote `fexchange0()`
  (bounds check, a second exchange check under `csEXCH`, `r1_pending` /
  `r1_buffs`, one `iob.p` in place of `pe` / `pd`). So the WDSP half of
  `12d020f2`-`1e26005f`-`0545b9a0` could not be re-applied: their final
  form was ported in one piece and those three commits now carry their
  piHPSDR half only. Every commit on the branch builds.
- **`wcpAGCpair.c` is now `wcpAGCpair.inc`**, included at the end of
  `wcpAGC.c` (it needs the private struct and `tp_peak()`). `wcpAGC.c`
  gains the `pair` / `slot` fields, two declarations, one line each in
  `xwcpagc()` and `destroy_wcpagc()`, and the `#include`; `wcpAGC.h` is
  untouched. The single AGC's code is upstream's.
- **What was checked.** Each of the pair's three steps (detect, state,
  output) was compared mechanically with 2.20's `xwcpagc()`: token for
  token the same, the state machine with the three detector values as
  arguments. `fexchange0_submit()` / `fexchange0_collect()` are 2.20's
  `fexchange0()` cut where it starts to wait for output; the overrun
  error is carried from one to the other. `test/binaural` on 2.20: linked,
  arm 2 = 0.25 x arm 1 exactly on every sample, 400 blocks in 0.04 s (no
  rendezvous timeout); unlinked ratio 0.94; unlink with an ear waiting
  0.6 ms, worst 1.7 ms over 500 toggles under load. The test needed
  `iob.p` for `iob.pd`. **Not checked:** the submit / collect split is
  only exercised in the radio, and nothing here has been on air.
- **`docs/TCI_PROTOCOL.md`**: TEST's findings 9 to 12 and this branch's
  section 10 both kept.

### Reconcile with TEST, 2026-11-21 (upstream `a6894cb5`, consolidated WDSP)

Rebased onto `TEST` `ad08600f` (30 commits; old tip kept as tag
`backup/feature-diversity-binaural-pre-rebase-20261121`).

- **PipeWire FL/FR commit dropped.** Upstream fixed it the same way in
  `02dcb49c` ("Corrected channel layout for PipeWire"); the branch now
  carries upstream's code there.
- **The consolidated WDSP** (`8c915c71`, `9dd93883`, `b71a9fae`) rewrote
  `wdsp.h` (every export as `WDSP_API`, sorted), `wdsp/Makefile` (deps on
  `wdsp_platform.h` in place of `linux_port.h`), `iobuffs.c/.h` and
  `wcpAGC.h`. The paired AGC is re-expressed on that shape and is still
  purely additive (489 lines in 7 files, none removed): three `WDSP_API`
  declarations in `wdsp.h` in its sorted order, `wcpAGCpair.o` in `OBJS`
  with `wcpAGC.o`'s dependency list.
- **What was checked against the new WDSP.** `xwcpagc()` in `wcpAGC.c`
  and `fexchange0()` in `iobuffs.c` are unchanged upstream, so the copy in
  `wcpAGCpair.c` and the `fexchange0_submit()` / `fexchange0_collect()`
  split still match them line for line. Upstream's `dexchange()` change
  (input copied before the output is released) is on the DSP thread's side
  and keeps the order the split relies on. The struct fields the pair reads
  (`ch[].exchange`, `iob.pd->exec_bypass`, `csDSP`, `wcpagc`) are
  unchanged. The new platform layer keeps the semantics the rendezvous
  uses (`InterlockedIncrement` returns the new value; the 100 ms wait is
  now a timed condition wait instead of a 1 ms poll).
- **Upstream's "unused ADC to max attenuation"** (`fb3c6e7e`) counts both
  ADCs as used while `diversity_enabled` is set, and the split only
  engages with it set, so ADC2 is not attenuated under the split.
- **Tests.** WDSP and piHPSDR (`DIVCAP=1`) build with no warnings; the
  `test/diversity` harness passes (8 of 8). A two-thread check of the pair
  on the new `libwdsp.a` (`make -C test/binaural run`, `test_agcpair.c`; run
  it after any WDSP update. Two AGCs as RXA builds them, arm 2 = 0.25 x
  arm 1, 400 blocks of 1024): linked, the outputs keep
  exactly that ratio (difference 0) and no rendezvous timed out (0.03 s);
  unlinked, each levels its own arm (ratio 0.94). Not run on a radio.

## Debugging and test suite for the ear split

This is the start of the test suite for the audio path of the split. Use it
before reasoning about what was heard: impressions of "phase", "delay" and
"missing" have each turned out to have a different cause from the one
first guessed (2026-10-02/03).

**What exists:**

0. **The WAV button** (`make DIVCAP=1` only, like Capture: it is a test
   feature and travels with it in the code; Diversity menu, "Record:"
   row): RX1's audio output as passed to `audio_write()` but **before the
   AF gain** (inverse of the panel gain, times upstream capture's 0.6),
   both channels, **16-bit PCM**, 48 kHz, streamed to
   `wav/<YYYYMMDD-HHMMSS>_<kHz>_<mode>_<presentation>.wav` with the
   per-block CSV beside it (presentation: `rx1`,
   `div-manual|null|sum|best`, `div-per-ear`, `div-sum-diff`, as at the
   start; `div` for a mode it does not know). Until 2026-12-22 Sum was named
   `div-null` and Null `div-sum` (looked up by number in the wrong order),
   so in older files read `div-null` as Sum and `div-sum` as Null. The CSV
   does not settle it: its `mode` column is the ear split, not the
   diversity mode. Stops on a second press or when the dialog closes. No length
   limit. Clipped samples are counted in the log. `src/ear_record.c`.
   16-bit because the first recording (CW, AGC on) spanned about 30 dB,
   -46 to -15 dBFS, against 16-bit's -95 dBFS floor; float's headroom
   was never used. Tested standalone: 30 s through the 11 s ring came
   back within half an LSB, clipping counted.
1. **The ear recorder beside a capture** (`make DIVCAP=1` only; the same
   `src/ear_record.c`, hooks in `rx_process_buffer()` in `src/receiver.c`).
   Armed and stopped with the Capture button (now on the "Record:" row, so
   reachable in Manual; it switches diversity on in the last objective if
   it is off, and in Manual starts the analysis thread for the capture
   alone, recording the manual weight as the live one), beside the I/Q capture of the
   same stamp:
   - `captures/ears-<stamp>.wav`: as the WAV button's file (pre-AF,
     16-bit, 48 kHz). Covers summed and both split
     modes.
   - `captures/ears-<stamp>.csv`: one row per `rx_process_buffer()` pass:
     `who` (receiver), `mode` (0 summed, 1 antenna per ear, 2 sum/diff),
     `paired` (on RX1's split pass, whether RX0's half was there; the right
     ear is dropped for the block if not), `rx1_cnt` (on RX0's pass, RX2's
     sample counter when RX0's buffer filled: **1023 = input blocks
     aligned**, anything else is the offset), `nsamp`, `bal_l`, `bal_r`,
     `af_db` (the AF setting taken out).
   - No I/O on the receive thread: a writer thread streams the files.
     Only one recording at a time: Capture's ears or WAV, whichever began.
2. **`test/diversity/devtools/py/ears.py`**: per mode run and per segment,
   each ear's level, the L/R lag maximising |cross-correlation| and the
   signed correlation there (negative = inversion), plus the counter
   values and dropped blocks. Reads any stereo WAV, so it also takes a
   sink-monitor recording (no CSV: one run). Checked on a synthetic file
   with a known 37-sample delay and inversion: both recovered exactly.
3. **What reaches the device**, recorded in parallel from the sink's
   monitor (command not yet tried here):
   `pw-record -P '{ stream.capture.sink=true }' --target <sink node.name> --format f32 captures/monitor.wav`.
   Our recording right and the monitor wrong puts the fault after
   piHPSDR; our recording wrong puts it in the split.

**Not yet covered:** the I/Q capture and the ear recording are not
time-aligned to the sample (only by stamp); nothing replays a capture
through the split offline; TCI's pair is not recorded.

## The AGC link and Balance ATT: state

Registered 2026-10-05 as LC-041 (the paired AGC), LC-042 (the menu
placement and alignment) and LC-043 (Balance ATT); 2026-11-21 LC-079
(Balance ATT in Manual), LC-080 (split teardown order) and LC-081 (unlink
and submit order). See the register in `docs/changes.md`. None of the
commits carries a `Local-Change:` trailer yet (open-items.md).

- **Paired AGC.** The state machine runs once per sample on the larger of
  the two arms' peaks and back-averages, and the one gain goes to both
  ears. `wcpAGCpair.inc` holds a *copy* of `xwcpagc()`'s per-sample
  arithmetic: if upstream changes it, the copy follows by hand. A linked
  channel whose partner is not running (off, slewing down, bypassed) runs
  alone at once; otherwise it would wait out the 100 ms timeout on every
  block and overflow the input. The ears must be fed in pairs while the
  AGCs are linked, which is what `rx_link_agc()` orders. An unlink lets a
  waiting ear go before it takes either channel's lock, so it never waits
  for the timeout (LC-081); both ears are submitted before either spectrum
  is drawn.
- **Balance ATT** (Diversity menu, under the ATT sliders). Asks the
  engine for the noise floor for 4 s (in Manual it first starts the
  analysis thread for the measurement and the check, LC-079), reads it, and puts the difference
  on the hotter arm's ADC (arm to ADC through `div_arm_swapped()`),
  capped at 31 dB, then re-reads after 5 s and reports the residual.
  Floor only: the overload flag is not used, since impulse noise trips it
  with no effect on reception. The floor exists in the Window, Carrier,
  CW and FSK/Digital references; **RADE V1 never transforms**, so for it
  the engine windows and transforms the blocks for the length of the
  request (`diversity_auto_noise_floor_demand()`), and digital's missing
  floor update was added.
- **Checked, and not:** `diversity_auto_att_changed()` chooses the sign of
  its weight rescale from the ADC index and does not read the arm swap.
  Capture T-022 (`docs/test-findings.md`) shows it right with RX1 on
  ADC1: arm 0 attenuated 14 dB, the held weight moved by exactly -14 dB.
  With RX1 on ADC2 it looks wrong and no capture covers it.
- **Test captures:** RADE V2 on LSB, four captures and a binaural WAV,
  recorded in `docs/test-findings.md` T-019 to T-023, for the diversity
  RADE V2 receive chain.

## Observations and open items

- **2026-10-03, operator by ear:** in the tracking modes (Null, Sum, Best)
  the **Antenna per ear** presentation inherits the correlator's work, heard
  as an instability; in Manual it does not. May be logical behaviour.
  Debugging deliberately left for now. Not traced: in the code, Antenna
  per ear feeds RX1 the raw arm 0 and RX2 the raw arm 1 with no weight
  applied, so the path by which the loop reaches the ears is not yet known.
  The recorder above is the tool to start from.
- Whether `0fd92651` (PipeWire FL/FR) changed what is heard: the operator
  reported it "may have changed it", not resolved it. Not measured.
- "Sum L / Difference R" is misnamed in Null, where the weight cancels, so
  the "sum" ear carries the null. Rename pending.
- Props from binaural carry its live auto weight in `diversity_gain` /
  `diversity_phase`, which TEST reads as the **manual** weight (seen:
  -27 dB, -185 degrees).
- TCI: upstream now allows a one-channel stream, which takes the left
  channel only; under the split a mono TCI client hears the left ear only.
- Client/server: the split is local to the radio (greyed on a client).
  Next stage of work.
