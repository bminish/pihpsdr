# WDSP 2.20's Adaptive Null Estimator against our engine, on the existing captures

Run 2026-12-16 on `devel/wdsp220` (LC-082 + LT-041 + LT-042), plan §5b level 2 in
[wdsp220-plan.md](wdsp220-plan.md). **Offline replay only: nothing here was heard or tested on air.**

## Method

- **Captures:** the whole `captures/` set, 182 files. Scored: 108 wideband (Window 52, Carrier 12,
  FSK/Digital 44), 44 RADE V1, 17 of 19 CW (2 have no segment of 40 blocks or more). Not scored: the
  11 RADE V2 captures (their scorer, `score_radev2.c`, is only on
  `history/diversity/radeV2-correlator`).
- **Our engine:** `run_ref` on today's engine (TEST `429229ca`), as recorded per reference, at
  TEST's settings: Sum, Flat, Follow, Min coherence Window 0.20 / Carrier 0.30 / Digital 0.30 /
  CW 0.10. Our Null was run the same way. RADE V1: `score_rade`'s own correlator, rebuilt today.
  Repeated: all 108 wideband Sum runs scored identically the second time.
- **WDSP:** `anull_ref` (LT-042), TAPR 2.20 `anull.c` unmodified at its defaults (time constant
  0.2 s, threshold 0.25, guard 1500 Hz, half-width 60 kHz). **Floor mode only**, with Combine off
  and on. Fed deterministically. Passband to the recorded RX filter, flushed on an attenuator change
  or a retune of 100 kHz or more. Its weight is applied as our combiner applies one:
  out = arm0 + (W1/W0)·arm1.
- **Scorers, unchanged from the earlier benchmarks:** `score_wideband.py` (passband SNR against a
  guard band; weight one block late), `score_rade` (librade synced frames; the same decoder for
  every stream), `score_cw.py` (key-down tone to noise). The only scorer change is LT-042's: a run
  that never acts is left out of `score_wideband.py`'s common start, where it used to push the start
  past the capture's end.
- **Reproduce:** `catalogue.py`, `bench_anull_wide.py`, `bench_anull_rade_cw.py`, `agg_anull.py` in
  `test/diversity/devtools/py/sweeps/`. The figures below are `agg_anull.py`'s output.

"Better arm" is the better of arm 0 and arm 1 alone, per capture. Wideband figures are from our
engine's first action, which takes its cold start out (Finding 38). Better/worse counts use a
0.5 dB margin.

## Results

### Wideband: passband SNR, dB

| All 108 captures | mean | median | better | worse |
|---|---|---|---|---|
| our Sum − better arm | +0.29 | +0.54 | 55 | 26 |
| floor − better arm | −0.70 | −0.02 | 14 | 31 |
| **floor + Combine − better arm** | **+0.58** | **+0.89** | 64 | 28 |
| floor − our Sum | −0.99 | −0.83 | 21 | 59 |
| **floor + Combine − our Sum** | **+0.29** | **+0.21** | 38 | 25 |
| our Null − better arm | −8.15 | −5.47 | 4 | 96 |

Combine − our Sum by reference: **FSK/Digital +1.03 mean / +0.59 median (24 better, 7 worse)**;
Window −0.30 / +0.06 (11, 14); Carrier +0.18 / −0.01 (3, 4).

**Floor mode applied a weight on 42 captures and never on 66** (its coherence stayed under the
threshold: no local noise it could find). Where it acted, it was +0.46 dB over arm 0 (median +0.07),
but −0.79 under our Sum (median −0.93). On the T-023 PV-inverter capture `113509` it nulled
throughout (coherence 0.70, passband −9.6 dB median by its own measure).

### RADE V1: synced frames (44 captures, better arm 10 911 in all)

| | total vs better arm | vs our correlator | captures better / worse than the correlator |
|---|---|---|---|
| our correlator | −33 | — | — |
| floor | −294 | −261 | 12 / 12 |
| floor + Combine | −25 | **+8** | 17 / 13 |

Most of floor's loss is two captures where it nulled and decode fell: `190715` (floor 185, arm 0
293, correlator 344, Combine 359) and `202743` (270 against 305 / 321). Calibration: `190516`
reproduces Finding 45's arm figures exactly (332 / 223).

### CW: tone to noise, dB (27 segments, 17 captures)

| | mean | median | better | worse |
|---|---|---|---|---|
| our CW − better arm | +0.33 | +0.35 | 12 | 3 |
| floor + Combine − our CW | −0.55 | +0.02 | 5 | 5 |
| floor − our CW | −1.94 | −1.07 | 2 | 19 |

## What it says about our design decisions (§5b), and what it doesn't

- **Combine is the one to take seriously.** The Guide calls it experimental and simulation-only.
  These are its first figures on our real antennas. Across 108 wideband captures it matches or
  beats our Sum, clearly on FSK/Digital (+1.03 dB mean). It ties on Window, Carrier, RADE V1 decode
  (+8 frames in 10 900) and CW (median +0.02). It's a noise-measured max-SNR weight, which is what
  T-027's still-unbuilt noise-weighted gain would be. **Its FSK/Digital result is evidence for
  building that, or for taking WDSP's estimate as its input. It's not proof:** one configuration,
  WDSP's defaults, and a scorer whose guard band sits where both methods measure their noise.
- **Floor mode on its own is a different tool.** It nulls local noise and otherwise passes arm 0. On
  captures recorded for diversity rather than for local noise it loses to our Sum (−0.99 dB mean,
  −261 RADE frames), because it can't take arm 1 when arm 1 is the better antenna. That's by design,
  not a defect. Its case is the local-noise capture (T-023), and there's only a handful of those.
- **Stand-down vs hold (settled #5):** on the 66 captures where floor never acted (its output is
  arm 0), our Sum is +1.11 dB mean (+2.57 on Window, 27 of 34 better). That's the value of combining
  over arm 0 alone on these captures. **It doesn't measure the dead-air level question T-026
  settled:** `score_level.py` wasn't run, and neither was the dead-arm-0 capture case.
- **Window in the passband vs estimation outside it:** our Null, run with the window on the passband
  as these captures were recorded, takes 5 to 10 dB off the passband SNR. Floor mode doesn't,
  because it never looks at the passband. That is the design difference row 4 asked about. **It's
  not a verdict on Null used as intended** (the window on an interferer). Scoring that needs
  captures recorded that way.
- **Timers (settled #1):** not tested yet. The passband modes (Acquire, re-capture, hold) weren't
  run, and that's where WDSP's timers live.

## Not done yet

Passband and passband-NNR modes (need Acquire times per capture, and the NNR models checked); a
sweep of the estimator's time constant and threshold; `score_level.py` (output level, pumping); the
11 RADE V2 captures; Route A (our mixer driven by WDSP's weights in the radio, plan step 5); CPU on
the Pi. A rough indication only: `anull_ref` ran a 60 s, 192 kHz capture in floor mode in 1.05 s
wall-clock on the i7-12700K.

## Weight smoothing: upstream TEST `770d2824` removed it (2026-12-22)

dl1ycf's "Towards WDSP auto-diversity" hands each block's weight to WDSP's diversity mixer as it is
(`div_cos = wr`). Old TEST eased the applied weight towards it, 0.15 of the remaining distance per block
(`DIV_SLEW_FRAC`), except straight after a change of objective (`div_jump`). Apart from the renames that is
the only change to `diversity_auto.c` between `429229ca` and `b19c0bfb`. WDSP's mixer (`wdsp/div.c`
`xdiv()`) ramps linearly from the old weight to the new across **one receive buffer** (about 5 ms at
192 kHz), against an engine block of 341 ms on these captures: it removes the click, not the block-to-block
jitter. So scoring a weight stepped once per block is a fair model of both paths.

**Method.** `run_ref --ref rade --mode sum`, built from old TEST (`429229ca`, smoothing) and from new TEST
(`b19c0bfb`, none), three runs each, scored on decode by `score_rade --weights` against the better single
arm (Finding 35's method). The two captures where the smoothing was known to matter (`234624` 37 frames,
`165826` 27 frames, Finding 35) and four where it was not.

| Capture | arm 0 / arm 1 synced | smoothing (3 runs) | none (3 runs) | difference |
|---|---|---|---|---|
| `20260902-234624` 40 m | 437 / 382 | **+26, +25, +26** | **−26, −27, −10** | **about −45 frames** |
| `20260902-165826` | 319 / 170 | **+57, +57, +57** | **+22, +22, +21** | **−35 frames** |
| `20260902-234508` | 462 / 299 | −2, −2, −2 | −2, −2, −2 | 0 |
| `20260830-110923` 60 m | 265 / 260 | 0, 0, 0 | 0, 0, 0 | 0 |
| `20260830-202743` | 305 / 257 | +16, +16, +16 | +16, +16, +16 | 0 |
| `20260829-233133` 40 m | 190 / 172 | +1, +1, +1 | +1, +1, +1 | 0 |

Synced frames against the better arm (totals 265 to 466). Mean decoder SNR moves by 0.5 dB at most.

**What it says.** Finding 35 again, on the new code: where the RADE correlator's answer is jumpy the
smoothing is worth 35 to 45 decoded frames, about a tenth of the total, and on `234624` it is the difference
between the combiner beating the better antenna by 26 frames and losing to it by 26; where the answer is
steady it changes nothing. Both captures end on very different weights with and without it (`234624`:
+12.2 dB −98° against −6.3 dB −110°). RADE V1 only: Window, Carrier and Digital were not scored here
(`py/score_wideband.py` would do it), and nothing was heard on air.

**After the rebase (LC-084, `0fec2f27`).** The same `run_ref` and `score_rade` on the rebased engine:
`234624` +26, +25, +26; `165826` +57, +57, +57; `234508` −2; `202743` +16, identical to old TEST.
