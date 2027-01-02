# WDSP 2.20: rebase plan and diversity-nulling exposure

Branch `devel/wdsp220`, made 2026-12-16 from `TEST` (`5e7f3194`). Status (2026-12-17):
**steps 1 to 4 done** (step 1 force-pushed to `origin/TEST` `429229ca`; step 2 `d16e4b70`, `5536fd67`;
step 3 on `feature/diversity-binaural`, `864789db`; step 4 done differently from planned, each
feature branch rebased onto `TEST` on its own, see below). §5b level 2 run on the existing captures,
floor mode only: [wdsp220-bench.md](wdsp220-bench.md). **Step 5's console built** (LC-083,
devel only, no plan to ship). **Next:** passband and NNR benchmarks, then on-air tests; the paired
AGC's port and rade_c `aae32b9` are untested on air.
**2026-12-22: rebased onto `TEST` `b19c0bfb`** (upstream `bdd7bd10`: his own `anull.c`, so LC-082
is dropped; the sample path now runs WDSP's diversity mixer a buffer at a time). WDSP Null keeps its own
hand-over and mixer, and LC-084 puts back the weight smoothing upstream removed; the open question
of which mixer WDSP Null should use is [Which mixer](#which-mixer-wdsp-null-on-upstreams-buffered-path-open-revisit).
Old tip: tag `backup/devel-wdsp220-pre-rebase-20261222`.
**2026-12-29: rebased onto `TEST` `ec931c02`** (upstream `1cd218bd`: Floor and NNR are filled, as rows of
the Diversity menu, so the console's estimator moved to id 1 and upstream's is not run while it is on).
Old tip: tag `backup/devel-wdsp220-pre-rebase-20261229`. Fixes to WDSP itself since 2.2.0:
[none released, five bugs reported](#wdsp-fixes-since-220-looked-up-2026-12-29).
Overview of everything since 2.20 arrived, with the operator's test order and blockers:
[wdsp220-summary.md](wdsp220-summary.md).

## 1. What upstream did (2026-12-16 fetch)

`upstream/TEST` moved `4e63ad25` → `c50a2115`, three commits:

| Commit | What | Effect on us |
|---|---|---|
| `93b25b99` | `profiles.c` typo: "free" RX/TX profiles were not stored | Bug fix, take it. One line, no conflict expected. |
| `f4272a88` | PS menu "SetPK" spin button | PureSignal UI only. |
| `c50a2115` | **WDSP 2.20** | 161 files, `wdsp/` only. 312k lines in the stat, 39k ignoring CR/whitespace (formatting churn). Adds `anull.h`, `functions.c/h`; deletes `impulse_cache.c/h`, `syncbuffs.c/h`. |

`upstream/master` also moved (TCI, XIT increment, scroll handler, profiles typo, ...). That's normal
master/TEST divergence and doesn't need action here.

### How dl1ycf's `wdsp/` differed from TAPR 2.2.0 at the import (2026-12-16)

Both main points have gone since: he added `anull.c` on 2026-12-19 and dropped NR4. How it stands now is under
[WDSP fixes since 2.2.0](#wdsp-fixes-since-220-looked-up-2026-12-29).

TAPR source: `~/sdr/OpenHPSDR-wdsp/wdsp 2.2.0/Source` (cloned 2026-12-16, HEAD `92e842f`).
Compared with CR stripped:

- **`anull.c` is left out.** `anull.h` is in, and `div.c` calls `anull_active`, `anull_feed` and
  `anull_weights`. `libwdsp.a` builds with those three undefined in `div.o`. pihpsdr still links
  (built and checked) because nothing in `src/` calls WDSP's Diversity Mixer (`xdivEXT`), so `div.o`
  is never pulled in. Once anyone calls `create_divEXT`, the link fails.
- He keeps NR4 (`sbnr.c/h`, hooks in `RXA.c/h`, `comm.h`, `wdsp.h`) and the Linux build files
  (`Makefile`, `make_*.c`, `zetaHat.bin`). These are his, as before.
- Whitespace-only changes in `icfir.h` and `zetaHat.c`.

TAPR `anull.c` builds on Linux against his tree with `-Wall` and no warnings. Every WDSP symbol it
needs is already in `libwdsp.a` (`wdsp_beginthread`, the critical sections, `nnet`, fftw plans).

## 2. What WDSP 2.20 offers for diversity ([Guide](WDSP_Guide_Rev_2_2_0.md#87-adaptive-null-estimator) §8.6, §8.7)

**Adaptive Null Estimator** (`anull.c`, up to 4 instances, up to 8 streams each). It works in the
frequency domain on ~21 ms frames, ~47 Hz bins at every rate, and runs on its own worker thread. It
only *estimates* a multiplier. Something else applies it: WDSP's mixer through `SetEXTDIVAutoNull`,
or "another combiner" (§8.7.6), which is our case.

- **Floor mode** (default): nulls broadband local noise, taking the multiplier from the estimation
  band *outside* the passband. It corrects for inter-path delay. Below the coherence threshold it
  applies nothing ("No local noise").
- **Passband mode**: the operator presses Acquire between overs. It tracks the target, holds while
  the wanted station covers it, and re-captures after a jump.
- **Passband + NNR**: an NNR network marks the wanted signal and the estimator acquires by itself.
  It costs the most CPU (Pi warning in the guide). Voice and CW only, not data modes.
- **Combining** (experimental, simulation only): max-SNR weights, including a reference-stream
  weight that is no longer 1. It overlaps with what our engine does.
- **Diagnostics**: `GetEXTANULLInfo` (16 values: state, coherence, depth, passband change, delay,
  dropped frames, **sync events**, ...), `GetEXTANULLCombineInfo`, `GetEXTANULLSearchInfo`.
- **Sync check** (§8.7.7): both DDCs on the same ADC and the same frequency should read coherence
  1.000, multiplier −1, delay 0. A whole-sample delay or sync events mean the firmware doesn't keep
  the DDCs aligned. This is cheap and worth having in any case.

**Conflict with our settled decisions:** the estimator has its own timers (0.5 s re-capture, the
3 dB "grew and stayed" hold, ~0.1 s restart). [settled-decisions.md](changes/settled-decisions.md)
forbids hangs and timeouts **in our engine**. We expose WDSP's estimator as WDSP built it and
measure it. We don't patch WDSP to fit our rules, and we don't copy its timers into our engine.

## 3. Our WDSP patch, and why it must be ported, not re-applied

Only `feature/diversity-binaural` (and the stale `devtest/everything`) touches `wdsp/`: the paired
AGC, about 528 lines.

| File | Our change | 2.20 status |
|---|---|---|
| `wcpAGCpair.c` (new) | the rendezvous between two channels' AGCs | Reads `struct _wcpagc` fields. **2.20 moved the struct out of `wcpAGC.h` into `wcpAGC.c`**, so the file no longer compiles. |
| `wcpAGC.h`, `wcpAGC.c` | pair hook (+3 / +5 lines) | `git apply --check` **fails** on `wcpAGC.h`. `wcpAGC.c` changed by 347 lines. |
| `iobuffs.c/h` | `fexchange0_submit` / `_collect`, the two halves of `fexchange0` | The text applies, **but `fexchange0` was rewritten**: bounds check and `WDSP_EXCH_CHANNEL`, `iob.pe` → `iob.p`, an `exchange` check inside `csEXCH`, new `r1_pending`/`r1_buffs` accounting with an overflow error, `ReleaseSemaphore` failure handling. Our halves are a copy of the *old* body, so they would be **wrong without any conflict showing**. They must be re-derived from the new `fexchange0`. |
| `wdsp.h` | 3 exports | Applies (offset 68/73). |
| `Makefile` | object + dep lines | Dep lines name `impulse_cache.h` and `syncbuffs.h`, both **deleted** in 2.20. Regenerate them. |

Porting `wcpAGCpair.c`: move `struct _wcpagc` into a private header (`wcpAGC_priv.h`, included by
`wcpAGC.c` and `wcpAGCpair.c`), so the pair logic stays in our file. That changes only a few lines
of `wcpAGC.c` and keeps the next WDSP update a small merge. The alternative is to put the pair code
inside `wcpAGC.c`, which makes every later TAPR update conflict there.

**As done (2026-12-17, `864789db`): neither.** The pair code stays in its own file, renamed
`wcpAGCpair.inc`, and `wcpAGC.c` `#include`s it at its end. A private header would have meant
moving the struct's ~70 lines out of `wcpAGC.c`, and the pair also calls `tp_peak()`, which is
`static` there, so it would have to be exposed as well. With the include, `wcpAGC.c` only gains
lines (the `pair` / `slot` fields, two declarations, one line each in `xwcpagc()` and
`destroy_wcpagc()`, the `#include`); `wcpAGC.h` is untouched. Deps: `wcpAGC.o: wcpAGCpair.inc`
added to the existing list rather than regenerated.

`feature/rade-native` and `feature/synth-sidetone` don't touch `wdsp/`.

## 4. Steps

Each step builds, and `make -C test/diversity run` passes, before the next. LC numbers start at
**LC-082**. Force-pushes go to `origin` only, and only with the owner's OK.

### Step 1: re-sync the base (routine, like 2026-11-21)

```sh
git tag backup/TEST-pre-rebase-20261216 TEST
git switch -c TEST-rebase-20261216 TEST
git rebase upstream/TEST          # one tooling commit, touches no wdsp/: expect a clean replay
make clean && make DIVCAP=1 && make -C test/diversity run
```

**Done 2026-12-16:** tag `backup/TEST-pre-rebase-20261216` (= `5e7f3194`); `TEST-rebase-20261216`
= `429229ca` on `c50a2115`, a clean replay with no conflicts. `make clean && make DIVCAP=1` builds;
the only warnings are two `-Wformat-truncation` in `src/tci.c`, upstream's file. `make -C
test/diversity run`: rc 0, 43 PASS. The 4 FAIL lines all fall under the 5 "KNOWN GAP, not counted"
entries (scheme migrations upstream dropped; the empty-band stand-down decided against in T-026).

Then `TEST` = `TEST-rebase-20261216`, and the force-push waits for an OK. Rebase `devel/wdsp220` onto
the new `TEST`. Record the re-sync in `upstream-reconcile.md`.

### Step 2: complete WDSP 2.20 (LC-082, WDSP-local)

Add TAPR `anull.c` verbatim (CRLF normalised like the rest of `wdsp/`), plus its `Makefile` entry and
deps. Nothing else in `wdsp/`. Smoke test: a small C harness that creates `anullEXT` with 2 streams,
feeds it two copies of one noise stream (expect coherence ≈ 1, multiplier −1, delay 0), then noise
plus an independent signal (expect a null on the floor). This goes in `test/diversity`.
**Done 2026-12-16:** LC-082 `d16e4b70` (TAPR `anull.c`, byte-identical, already LF; Makefile
lines hand-made since `makedepend` isn't installed), LT-041 `5536fd67` (`test_anull`, in `make run`).
pihpsdr builds clean with `DIVCAP=1`; `make -C test/diversity run`: rc 0, 84 PASS (41 of them
`test_anull`), the same 4 known-gap lines. `test_anull` results: sync check exact at 48/96/192/384 kHz
(coherence 1.0000, 1.0000 at 180.00°, delay 0, no sync events, no drops). Floor mode at 48 and 192
kHz: multiplier within 0.06 % of the cancelling one, null −33.0 dB = the ideal weight's (receiver
noise 40 dB down sets it). No local noise: state 3, weights 1, 0. All on synthetic signals; nothing
yet on real captures.

Learned for the replay tool: the estimator drops a frame if its worker is busy (`info[8]`), so a
file fed faster than the worker loses frames at random. Feed one transform (`info[13]` samples),
then wait for `info[7]` to count it. `test_anull`'s `feed()` does this. `info[6]` (delay) is in
seconds: the phase slope in rad/Hz over 2π (TAPR `anull.c:134`, `:2184`).

**Upstream: settled.** dl1ycf added the same `anull.c` himself in `0b958653` (2026-12-19). The draft note to him about it was never sent and is deleted.

### Step 3: port the paired AGC (re-expressed LC-077 to LC-081 WDSP part)

Rebase `feature/diversity-binaural` onto the new base into `devel/wdsp220`. Port it as described in
§3: private header, `fexchange0_submit`/`_collect` re-derived from the 2.20 `fexchange0` (keep
`csEXCH` held from submit to collect, plus the new `r1_pending` accounting and error codes),
regenerated deps. Then run **`test/binaural`** (`test_agcpair`), which our memory rule requires
after any WDSP update, plus the ears suite.

**Done 2026-12-17, on `feature/diversity-binaural` itself** (rebased onto `TEST`, `f6678c33`), not
into `devel/wdsp220`. The branch's final WDSP patch (the WDSP half of `12d020f2`, `1e26005f`,
`0545b9a0`) went in as one port commit, `864789db`, directly on `TEST`; those three commits keep
their piHPSDR half, so every commit builds the radio. Include file, not private header (§3).
- The pair's detect / state / output steps are token for token 2.20's `xwcpagc()` (checked by
  script). 2.20 added a true-peak detector, hang only with a hang time, and fixed-gain mode through
  the delay line; all three are in the copy.
- `fexchange0_submit` / `_collect` are 2.20's `fexchange0` cut where it starts to wait for output;
  `csEXCH` held between; the overrun error carried from submit to collect.
- `test/binaural` on 2.20 (after `iob.pd` → `iob.p` in the test, `6ce64fd1`): linked difference 0,
  400 blocks in 0.04 s; unlinked ratio 0.94; the same as on 2026-11-21 (0, 0.03 s, 0.94), so
  decision point 2 (§7) did not trigger. Unlink with an ear waiting 0.6 ms, worst 1.4-1.7 ms over
  500 toggles. Diversity suite unchanged (43 PASS, 4 known gaps).
- **Not checked:** submit / collect are only exercised in the radio (the test drives the AGC
  directly); nothing on air. The ears suite (`ears.py`) needs recordings from the radio, so it waits
  for the on-air run. `test_agcpair` does not build on the commits between its arrival and
  `6ce64fd1`.

### Step 4: bring in the other feature branches

Rebase `feature/rade-native` and `feature/synth-sidetone` onto `devel/wdsp220`. Neither touches
`wdsp/`. Conflicts, if any, will be in `src/receiver.c`, `radio.c` and the `Makefile`.
`devel/wdsp220` becomes the integration branch that `devtest/everything` used to be. Retire
`devtest/everything` (34 behind, an old copy of the AGC patch) once this works.

**Done differently, 2026-12-16/17, by the owner's choice:** each feature branch was rebased onto
`TEST` on its own, not into `devel/wdsp220`, and pushed to origin and gitea with backup tags.
`devel/wdsp220` stays the estimator branch. **No integration branch was made, and
`devtest/everything` is not retired.**
- `feature/rade-native`: 147 commits, no conflicts. It is also built against rade_c's
  latest, `aae32b9` (Opus 1.6.1; Opus's include folders first). It is the same as `23c3746` on all
  98 RADE captures offline, but untested on air (`28d4483` is the last checked there). It brings in
  four commits that were only on gitea (`28d4483` pin, kiss_fft fix, Reporter version). Details:
  that branch's `docs/rade/signal-paths.md` §9.
- `feature/synth-sidetone`: 8 commits, no conflicts; sidetone tests pass.
- `feature/diversity-binaural`: step 3 above; `docs/TCI_PROTOCOL.md` keeps TEST's
  findings 9-12 and the branch's section 10.

### Step 5: expose the estimator (LC-083 on): console built, see "As built"

Route A, recommended: **the estimator next to our combiner** (§8.7.6). Feed `xanullEXT` the same two
streams the engine sees (the combine point in `receiver.c`, before `fexchange`), read
`GetEXTANULLWeights`, and let the engine apply them as a new weight source.

- Engine (`diversity_auto.c`, ours): new setting `div_null_mode`: Off / Floor / Passband / Passband
  NNR, with optional Combine. It runs the estimator's lifecycle exactly as §8.7.5 lists: flush and
  set the rate on band/antenna/rate change; set passband + shift on every filter/RIT/CW change; pick
  the NNR slot from the mode (0 voice, 2 CWL/CWU, never in data modes); for CW, a 200 to 3000 Hz
  estimation passband on the receiver's sideband.
- The engine's own weight and the estimator's stay separate variables (ownership rule 2).
  `auto_div_*` gets the estimator's result only while that source is selected. No silent fallback
  to our references if the estimator is unacquired; show its state instead (rule 3).
- Status out (engine-owned): state word per the §8.7.8 table, info[4] "Nulling −N dB",
  SearchInfo "Searching n / 8", and dropped frames + sync events watched (a warning, not a number).
- Menu: Mode, Acquire, Hold, "Copy to manual" (weights → `man_div_*`). This is dl1ycf's file, so it
  gets the **minimal** menu half in our LC plus a write-up in `menu-notes-dl1ycf.md`.
- Mode-dependent bits (NNR slot, CW passband rule) go to `profiles.c` (rule 4).
- `diversity_capture` records the estimator's info[] per block, so replays can score it.
- Client/server: deferred, as with everything else.

**As built (LC-083, 2026-12-16), a development console, not the above yet. Devel branch only, no
plan to ship:** the console, its dialog and the side-by-side windows (the Diversity menu and WDSP
Null both outside `sub_menu`) are test tools for comparing the estimator with our engine on air;
none of it goes to TEST or upstream. The estimator went in
as its own module beside our engine rather than inside `diversity_auto.c`, so it can be tested on
air now and taken out or folded in later without touching the engine:

- `src/wdsp_null.c`: estimator id 1 (0 until 2026-12-29; upstream now runs 0 for its Floor and NNR rows), created on the first enable and never destroyed while the radio
  runs. `rx_add_div_iq_samples()` hands it every sample pair while **WDSP Null** is on; our engine
  is still fed meanwhile, so switching back finds it current. Batches of 1024, then `xanullEXT` and
  `GetEXTANULLWeights`. Both multipliers applied, W0·arm0 + W1·arm1 (with Combine on, W0 is not 1),
  moved in a straight line across the next batch as `xdiv()` does. That is a mixer of our own
  rather than "the engine applies them as a new weight source", because our mixer weights arm 1
  only and Combine needs both.
- Follows the receiver once per batch as §8.7.5 asks: rate → `SetEXTANULLSamplerate` + flush; band
  or either ADC's step attenuator → flush; passband = RX filter + shift, shift = `rx_set_offset()`'s;
  passband modes in CW take 200–3000 Hz on the sideband (switchable); voice/CW change → NNR slot 0/2
  (+1 for Premium), applied on the GTK thread because a model load is slow.
- `src/wdsp_null_menu.c`: every setting (Mode, Combine, Acquire, Hold, Restart, Copy to manual, NNR
  Standard/Premium, CW band rule, Time constant, Threshold, Guard, Half-width, Defaults) and every
  readout (state word per §8.7.8, "Nulling −N dB", Searching n/8, coherence, depth, applied,
  inliers, delay, both multipliers, frames, dropped, sync, restarts, nfft/bin width, last step, all
  of CombineInfo and SearchInfo), with warnings for Diversity off, sync events and dropped frames.
  Reached from one **WDSP Null...** button in the Diversity menu (the only line in dl1ycf's file).
  On devtest/everything (LC-086) it is the Diversity Mode **WDSP** instead: the controls are a panel
  of the Diversity menu, and the mode is the only on/off.
- Settings saved in the props file, except On and Hold, which start off. Not on a client.
- Not done from the list above: the NNR slot and CW rule follow the receive mode directly, and there
  is no `profiles.c` entry, since they are not operator settings; `diversity_capture` does not
  record the estimator's info[] (replays use `anull_ref`). WDSP's own holds and restarts are part
  of its estimator, not our engine, so the no-timers decision is not touched by them.
- Tests: `test_wdsp_null` (LT-043) runs the module against the real `libwdsp.a`. It checks the null
  through the mix, that the passband reaches the right bins in USB and in CWU with an offset (with
  a mirrored control that must fail the same check), Copy to manual, flushes, and that re-enabling
  starts from arm 0 alone. `test_anull` checks the GTK-side mirror `wdsp_null_ids.h` against
  `anull.h` at compile time. `anull_ref` takes the same tunables (`--guard --half --hold --premium
  --no-cw-band`).

Route B, **not as the radio's path, but as a comparison**: switching pihpsdr to WDSP's own
`xdivEXT` mixer would replace dl1ycf's mixer in `src/` and drop our references (RADE, CW, Carrier,
Window). As a *test configuration*, though, the whole WDSP chain (`xdivEXT` + `anull`, every mode,
Combine on and off) is our best outside check on our own design. See §5b.

## 5. Benchmarks (step 6, before any air time)

1. **No regression from 2.20 alone.** On the step 1 build: `make -C test/diversity run` (functional
   suite), `bench_cpu` paced and hot, `pi_bench` bundle on the i7-12700K and the CM5, compared
   against `docs/archive/diversity/bench/pi5-rerun-20261008.md`. 2.20 changed NNR/`nnet`, `emnr`, `channel.c`,
   `iobuffs`, `resample` and `rmatch`, so check rates up to 1536 kHz (`test_rates`).
2. **Paired AGC:** `test/binaural`, ears suite, before and after the port (the same numbers, or the
   difference explained).
3. **Estimator CPU:** add anull to `bench_cpu`/`pi_bench` per mode (Floor, Passband, Passband NNR
   Standard, NNR Premium) at 48/96/192/384 kHz, as a share of one Pi core, paced. Watch info[8]
   (dropped frames) on the Pi: the guide expects NNR to struggle there.
4. **Offline replay of existing DIVCAP captures** (`divcap_replay`, `run_ref`, `score_rade`,
   `score_radev2`): run the estimator over the T-0xx captures and score
   - passband noise reduction (info[4]) and coherence on the local-noise captures;
   - RADE V1/V2 synced frames / aux bit errors: estimator (null, then null+combine) vs our engine vs
     arm 0 alone;
   - false acquisition on CW/SSB/tune carriers (this matters for RADE V2, per T-027).
   Report what was measured and nothing beyond it (the LC-037 lesson).

## 5b. WDSP's native chain vs ours: comparison and design check

WDSP's mixer itself (`div.c`) is a weighted complex sum, `out = Σ wᵢ·zᵢ`. A new weight is ramped
linearly across one buffer. The decisions are all in `anull`. Ours: `z0 + w·z1` with arm 0 fixed at
1 (`receiver.c:1315`, `:1324`), then `div_norm` levelling to arm 0's level (LC-055), with the weight
from `diversity_auto.c` (Sum / Best / Null, references Window, CW, FSK/Digital, Carrier, RADE V1).
So the comparison runs at two levels.

### What it can confirm or disprove

| Our decision | WDSP 2.20's choice | Settled by |
|---|---|---|
| No hang, no timeout anywhere (settled #1, measured LC-014) | Timers: ~0.5 s re-capture after a jump, hold on a 3 dB rise until Acquire, restart on a sudden path change | Replay the LC-014 lock-drop captures through both; synced frames / decode |
| Hold the last weight through fades (settled #2) | Passband modes hold while obscured: **same** | Expect agreement; a difference would be a finding |
| No empty-band stand-down (settled #5, T-026) | Floor mode below threshold applies **no** multiplier: the reference passes alone, which *is* a stand-down to arm 0 | The 27 T-026 captures with empty stretches: dead-air level vs arm 0; and the dead-arm-0 capture, where falling back to the reference is the wrong answer |
| Decision taken from an analysis window in the passband (Window/Null) | Floor: estimated **outside** the passband; passband: acquire/NNR-masked | Local-noise captures: passband reduction, and how much the wanted signal moves |
| Auto bin width, 24 / 12 Hz (LC-050 to LC-053) | Fixed ~47 Hz, ~21 ms frames | Same captures: null depth and tracking. Also bench CPU |
| Level output: output held at arm 0's level (LC-055) | Combine: noise floor held where the null puts it, signal rises, AGC takes it up | Listening plus measured output level/SNR. Does either pump the AGC? |
| Noise-weighted gain, still to be built (T-027) | Combine **is** a noise-measured max-SNR weight | If Combine wins on the T-027-type captures, that's evidence for building ours, or for using WDSP's estimate as its input |
| Signal-specific references (RADE pilots, CW, Carrier); RADE V2 blind scalar weight | Signal-agnostic; NNR for voice/CW | RADE V1/V2 captures: decode, aux bit errors, false lock on CW/SSB/tune carriers |
| Arm 0 weight fixed at 1 | Reference weight ≠ 1 under Combine | Check the ratio rule (§8.7.9) gives the same output up to level |
| Weight slew (ours) | Linear across one buffer | Mixer-level test below: clicks/transients at a step |
| (no equivalent found yet: to check) | Measures and corrects the inter-path delay; counts sync events | Find out whether our engine does either. If not, is a delay ever large enough to matter on our antennas? |

Every row is a question, not a forecast. Results are reported as measured, with "not measured"
where they aren't (the LC-037 lesson). A settled decision changes only if a capture shows our
current rule failing (settled-decisions.md, preamble).

### Level 1: the mixers alone

Drive both mixers with the **same** weight sequence (from a capture's logged weights, plus
synthetic steps) on the same capture, then diff the outputs. Agreement apart from the ramp shape
isolates every later difference to the estimators. The steps show what each ramp does to the
audio (click energy at a 180° step, for example).

### Level 2: whole chains, offline (the main benchmark)

New tool `test/diversity/devtools/wdsp_div_replay` (links `libwdsp.a` with `anull.c`). It reads a
DIVCAP capture and runs on identical input:

1. our engine (as `run_ref` does), each relevant reference;
2. `xdivEXT` + `anull`: Floor, Passband (Acquire from a scripted time, or several), Passband NNR
   (voice/CW slot by mode), each with Combine off and on;
3. arm 0 alone and arm 1 alone, as baselines;
4. optionally, our mixer driven by `anull`'s weights (Route A, which is what we'd ship).

It writes the mixed IQ, the per-block weight, `GetEXTANULLInfo`/`CombineInfo`/`SearchInfo`, and
our engine's status, all with timestamps. Scoring reuses what exists: `score_rade` / `score_radev2`
on RADE captures; passband noise and output level; time to first null / first lock; and weight
jumps and their timing. CPU goes into `bench_cpu` / `pi_bench` per configuration and rate.

Captures: every capture that has a finding behind it (LC-014, T-026, T-027, T-030, the RADE V2 160 m
set T-028 to T-035, the AM 1008 set), plus new ones taken for this (§6).

### Level 3: on air, side by side

Fading makes sequential A/B weak. Two ways to compare the chains at the same instant:

- **Record and replay (needs no new radio code):** take DIVCAP captures on air, then run every chain
  over them offline. This is the default; most of §6 is captures.
- **Live A/B (feasibility to check first):** run the WDSP chain on the same two DDC streams in
  parallel with ours, feeding a second RXA channel or one ear of the binaural output, so the operator
  hears both at once. It's only worth building if replay leaves questions that need ears.
  Capture-build only (`DIVCAP=1`), never upstream.

## 6. On-air test plan (step 7)

Captures are taken from the desktop, and I record each one in `test-findings.md` under the next free
T number (T-036 unless one has been taken since). ADC1/ADC2 names in all notes.

| # | Test | Pass looks like |
|---|---|---|
| A | **Sync check:** both DDCs on ADC1, same frequency, every rate 48 to 384 kHz, then retune and change rate | coherence 1.000, multiplier −1, delay 0, sync events 0; repeated for P1 and P2 |
| B | Floor mode on a known local hash (the 160 m / 80 m captures' source) | "Nulling" in ≲0.1 s after a band change; info[4] figure recorded against our engine on the same capture |
| C | Passband mode on an in-passband warble, Acquire between overs | acquires in ~0.2 s, holds through overs; note when re-Acquire is needed |
| D | Passband NNR on SSB with the warble, desktop and Pi | acquires without Acquire; dropped frames on the Pi |
| E | CW: narrow filter, estimator given 200 to 3000 Hz | null heard in the narrow filter; no CW-model nulling of the wanted CW |
| F | Data modes: floor/passband only, never NNR; RADE V2 with the estimator as the weight source | no false lock on CW/SSB/tune carriers; decode vs our engine |
| G | Combine (experimental) on fading DX, ADC1 inverted L / ADC2 loop | 1 % point and average vs null-only vs our engine; whether the antennas fade independently enough |
| H | MW/AM (MW_dual / MW_loop_bev configs) | AM behaviour (the guide says unevaluated) |
| I | Regression on air: PureSignal (2.20 retuned it), binaural ears, synth sidetone, RADE native | unchanged behaviour |

Client/server sessions are not tested in this round (deferred).

## 7. Order and decision points

1. Step 1 re-sync → **OK needed to force-push `origin/TEST`.**
2. Steps 2 and 3 → benchmarks 1 and 2. If the AGC port changes `test/binaural` numbers, stop and
   explain before going on. (Done 2026-12-17: unchanged, see step 3.)
3. Right after step 2, build `wdsp_div_replay` (§5b level 1 and 2; it needs only `libwdsp.a` with
   `anull.c`) and run the WDSP chain over the existing captures. Its results shape step 5: which
   anull modes are worth exposing, and whether any of our settled decisions needs a new capture.
4. Step 4. (Done 2026-12-17, each branch onto `TEST`; see step 4.)
5. Step 5, engine first, then the minimal menu → benchmarks 3 and 4, and §5b row 4 (our mixer on
   anull's weights).
6. On-air A first (if sync fails, nothing else about the null can be trusted), then B to I.


## WDSP fixes since 2.2.0 (looked up 2026-12-29, again 2027-01-01: nothing new released)

**None released.** TAPR's repository is still at `92e842f` (2.2.0, 2026-12-15), the version we have.
Compared file by file (whitespace ignored, the generated tables included), `wdsp/` differed from it only by
dl1ycf's two build helpers, now that NR4 is gone; LC-089 and LC-092 are now the other differences. Thetis'
development branch took 2.2.0 on 2026-12-23 and has not changed WDSP since; its copy is the same.

Five 2.2.0 bugs were reported to TAPR on 2026-12-24 from another program (AetherSDR), each with a small
suggested patch; none is answered or taken by TAPR yet
([issues 11 to 15](https://github.com/TAPR/OpenHPSDR-wdsp/issues)). For us:

| Issue | Fault | Here |
|---|---|---|
| **11** | An equaliser point at 0 Hz makes `eq_impulse()` divide 0 by 0: every output sample is NaN | **Reachable, reproduced against our `libwdsp.a`, RX and TX; fixed here, LC-089** (below) |
| **12** | **Fixed here 2027-01-01, [LC-092](archive/diversity/changes/lc-engine.md#lc-092).** ANF or ANR already on when a channel starts with a Low Latency (minimum-phase) filter: the filter diverges | **Reproduced, as bad as reported**: about 11 times the normal output in the first second at 2048 taps (6 times at 8192), and ANF still lets most of the tone through after 26 s (2.8 against 0.5 when it works; 3.5 with ANF off). ANR recovers. Not with Linear Phase, and not when ANF / ANR is switched on while receiving. In piHPSDR that is a start with ANF or ANR saved on and Low Latency chosen; other channel restarts were not tried. AGC was off in this test. The report's one-line suggestion for each is what LC-092 applies |
| 14 | Restarting a channel that is no longer fed waits 100 ms | Known here; LC-080 (`feature/diversity-binaural`) avoids it for the ear split. The patch adds an option we would have to call |
| 15 | Every filter keeps a minimum-phase workspace, used or not (13.6 MB each at 8192 taps), planned slowly without wisdom | Memory and first-start time only; of interest on a Pi. Not measured here |
| 13 | A PureSignal thread still busy 5 s into closing the TX channel uses freed memory | Only at exit, with a stalled disk. Ignore |

**Issue 11 in piHPSDR.** `profiles.c` sets the default equaliser points without the third one (index 2, 100 Hz
elsewhere), for RX and TX, so it is 0 Hz until the operator moves it. The equaliser menu does not show
this: its spin button starts at 10 Hz. The built-in TX profiles **Contest** and **DX** switch the TX equaliser
on. With their values, every TX sample comes out NaN; with the point at 100 Hz none do. The RX equaliser does
the same in any mode whose third point is 0. Switching the equaliser off cures it at once (checked for
25 s). What a radio then sends is not known: **measured on WDSP's output only, not on a radio.** The same
line is in WDSP 2.11, so this is not new with 2.2.0, and `profiles.c` is the same on dl1ycf's `TEST` and `master`.

Either end cures it: the suggested one-line guard in `eq.c` (tried, 0 NaN on RX and TX, 100 Hz case unchanged),
or a default of 100 Hz in `profiles.c`, which does not help a props file that has the 0 saved. **The guard is
applied: [LC-089](archive/diversity/changes/lc-engine.md#lc-089).** On a build without it: in the equaliser menu, set the second
frequency in the left column to 100 Hz.

## Which mixer: WDSP Null on upstream's buffered path (open, revisit)

Since upstream TEST `770d2824`/`bdd7bd10`, `rx_add_div_iq_samples()` fills RX1's `div0`/`div1`
buffers and runs WDSP's diversity mixer (`xdivEXT()`) once per receive buffer; our engine's weight
reaches it through `rx_set_div_rot()`. WDSP's mixer can also drive the estimator itself:
`SetEXTDIVAutoNull(id, anull_id)` makes `xdivEXT()` feed `anull` and take its weights
(`use_auto`). Upstream's `DIV_WDSP_FLOOR`/`DIV_WDSP_NNR` modes, empty so far, look like the start of
that. Two ways to run WDSP Null on this path:

| | (a) our hand-over (**chosen 2026-12-22**) | (b) WDSP's own link (`SetEXTDIVAutoNull`) |
|---|---|---|
| Who feeds the estimator | `wdsp_null_mix()`, 1024-pair batches | `xdivEXT()`, one receive buffer at a time |
| Who applies W0, W1 | our ramp, per sample, into RX1's buffer; `xdivEXT()` is not run for that buffer | WDSP's mixer, ramped across the buffer |
| Live record (LT-044) | describes what is mixed | would read the weights after each buffer |
| Copy to manual, `test_wdsp_null` | unchanged | unchanged / needs a mixer in the test |
| Ear split Sum/Diff (devtest) | `wdsp_null_terms()` gives both terms | the mixer gives the sum only |
| Code of ours | the console's mixer stays | less: the mixer is upstream's |
| Where upstream is heading | parallel to it | probably the same thing |

**Why (a) for now:** it changes nothing that has been tested, the record stays true, and the ear
split keeps both terms. **Why revisit:** WDSP is developing fast (2.20 to 2.2.0 in a week), upstream's
WDSP modes will probably use (b), and two mixers in one path is a cost. Revisit when upstream fills
`DIV_WDSP_FLOOR`/`DIV_WDSP_NNR`, or when WDSP's mixer or estimator interface changes again.

How (a) sits in upstream's function: the choice is latched when a buffer starts (`wn_buffer`), so no
buffer is half one mixer and half the other; while WDSP Null is on, `wdsp_null_mix()` writes each
output sample into `iq_input_buffer` and `xdivEXT()` is skipped. RX2 still gets arm 1 from `div1`.
Switching back, WDSP's mixer ramps from where it was left to our engine's current weight. Not run on
a radio since the rebase.

**2026-12-29:** upstream has filled Floor and NNR, and used neither (a) nor (b): `rx_add_div_iq_samples()` runs
`xanullEXT()` once a buffer and hands its weights to the mixer with `SetEXTDIVRotate()`. WDSP Null stays on (a);
the question stays open.
