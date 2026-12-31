# Findings on TEST

Captures taken and measured on `TEST` itself (bminish/pihpsdr), with the
engine and tools as they are here. The feature branches' record is in
`docs/archive/diversity/diversity-measurements.md` and keeps its own numbering; findings
here are numbered T-001 onwards so the two never collide.

**Numbers used twice.** Two branches kept counting from the same `TEST`, so here T-026 to T-030 each mean two things: the captures of 2026-10-05
on 7.0879 and 1.984 MHz (T-024 to T-035, from `feature/diversity-binaural`), and the entries with a heading of their own (T-026 from `TEST`, T-027
to T-030 from `feature/rade-native`). Elsewhere a plain "T-027" to "T-030" is the RADE V2 one. They are not renumbered, because commit messages and
other documents cite them. T-036 on is one sequence; the next free number is T-040.

## T-001: two RADE V1 stations on 20 m, the weak one out of any combiner's reach

**Capture.** `divcap-20260930-175445.divc`: Saturn/G2, 14.236 MHz DIGU,
filter 750–2250 Hz, 192 kHz, 32768-point blocks (171 ms), 59.9 s. Both
attenuators at 0 dB. RADE V1 reference, Sum, 2 s averaging, no context
changes. The recording started before diversity was entered. Taken with
`TEST` at `35cff352`, the first RADE capture after LC-015 fixed the menu.

Operator's description: two RADE V1 stations in QSO. One is strong and
heard for a few seconds; the other is very weak and below decode on
FreeDV. Band noise, little or no analog interference.

**The replay reproduces the recorded run exactly:** 351 blocks checked,
0 differ.

### What happened, second by second

From the passband power on each arm (against a guard band), the
correlator's replayed state, and the weight the whole engine applied:

| Time | On the air | Correlator | Weight applied |
|---|---|---|---|
| 0–5 s | nothing visible above band noise | searching | 1 (cold start) |
| 5–6 s | weak station's pilot caught | candidate at +10 Hz, locks with pilot/floor **2.76** (2.5 needed) | +2.1 dB −25°, from about a second of data |
| 6–16 s | weak station, within ±1.5 dB of band noise | locked but frozen (quality 0.05) | held |
| 16.4–20 s | **strong station**, 7–17 dB above noise, arm 1 5–6 dB hotter | resync: pilot found 375 samples and −11.9 Hz away, new lock at 0 Hz, pilot/floor **7.62** | slews from the weak station's weight, settles at +5.7 dB −65° around 21 s |
| 20–38 s | weak station again, at noise level | frozen on the strong station's lock | held; it moved about 1 s past the end of the over while the freeze gate caught up |
| 38–60 s | weak station | resync finds a pilot 247 samples and +15.6 Hz away; it **fails confirmation twice** (pilot/floor 1.80, 2.02) | held |

### Decode, and what any combiner could have done

Scored by `score_rade`; frames in sync:

| Stream | In sync |
|---|---|
| Arm 0 alone | 39 of 40 |
| Arm 1 alone | 38 of 40 |
| Engine (the weight the radio applied) | 31 (**−8** against the better arm) |
| Correlator's raw weight | 24 |
| Best of 40 fixed weights (\|w\| −6 to +6 dB, every 45°) | 38 |

- **All ~40 decodable frames are the strong station's 4 s over.** Both
  arms decode it at 95–97 % on their own, so there's nothing for a
  combiner to add.
- **The −8 is within the scorer's own noise** (corrected by T-003).
  Frame counts move in steps of about 7–8 (22 / 24 / 31 / 38), one
  decoder sync period, and `score_rade` itself varies by one period
  depending on stream layout. The engine did start the over on the weak
  station's held weight and needed about 3 s to settle, but this capture
  can't show that it cost anything.
- **The weak station is out of reach of any fixed weight.** Across the
  whole grid, none syncs it: the best is 38, below arm 0 alone. A
  two-antenna combiner adds at most 3 dB, and the grid is within about
  0.7 dB of any static optimum. So the weak station is further below the
  decode threshold than combining can recover, at least as a static
  channel.
- **The correlator can see it, intermittently.** It locked once at
  pilot/floor 2.76, and later candidates reached 1.8–2.0 against the 2.5
  needed to confirm. So its pilot sits right at the detection edge,
  which is consistent with a signal the decoder can't use.

### Checked against the feature branch

`feature/auto-diversity`'s engine gives exactly the same result on this
capture: 31 in sync, −8, in two runs of each. On this evidence there's
no RADE tracking regression on `TEST`. The earlier impression of one came
from the "Measure on" menu bug (LC-015), which had been running
FSK/Digital with RADE V1 selected.

### What would make a capture useful for the weak-signal case

- **A weak station close to threshold,** decoding intermittently on at
  least one antenna, rather than one that neither antenna nor any fixed
  combination can sync. That's the only case where a 0–3 dB combining
  gain changes the decode.
- **Longer overs.** With 4 s of signal, the score is dominated by the
  decoder's sync time, in ~0.8 s steps.

### Open, from this capture

- **The held weight at a changeover.** The strong station's over started
  on the weak station's weight. With both arms decoding anyway, it cost
  only a sync period here. On a marginal station it could matter more.
- **The freeze gate's lag.** It let about 1 s of post-over noise into the
  strong station's weight before freezing. This is the "gate engaging"
  kick `test_rade` already reports.

Neither is acted on: both would need a capture where they visibly cost
decodes.

## T-002: band noise produces no lock

**Capture.** `divcap-20260930-175944.divc`: 14.236 MHz DIGU, 0/0 dB,
RADE V1, Sum, 0.22 s averaging, 60 s. Band noise, per the operator.

The replay reproduces the run exactly. Neither antenna decodes anything,
and the correlator never locks. It raised two candidates on noise, and
both failed confirmation. So the acquisition search does produce false
candidates on dead air, and probation rejects them: no false lock, and no
weight fitted to noise.

## T-003: `score_rade`'s decoder streams are not independent

Found while scoring T-004 and T-005. `score_rade` runs all its streams
through librade in one process: each antenna, the correlator, and every
`--weights` file. Those streams affect each other:

- On `180822`, arm 0 alone scores **98** frames in sync with one extra
  weight stream and **106** with two.
- A weight of exactly 0 *is* arm 0 alone. Given twice in one run, the
  two copies score 98 and 106.
- It's repeatable run to run for a given layout, so this is shared state
  inside the decoder, not randomness.

The difference is one decoder sync period (about 8 frames). So:

- **A difference of one sync period or less is noise.** Only compare
  streams within a single invocation with the same set of streams.
- Earlier results that rely on a difference that small are not
  established. That includes T-001's −8, and `190932` in LC-014's table
  (+3 against −2). The LC-014 conclusion rests on larger differences
  (−51, −30 frames) and stands.
- **To fix:** give each stream its own process (or its own librade
  instance). That's a tooling change for later.

## T-004: multipath moves the pilot by tens of samples, and resyncing on it is right

**Captures.** 40 m RADE V1, DIGL, 0/0 dB, each a single station, weak,
with significant multipath (operator): `180235` (7.177 MHz, averaging
changed from 0.22 to 0.42 s at block 137), `180822` (7.177 MHz, 0.42 s)
and `180949` (7.190 MHz, 0.42 s). The replays reproduce the radio's lock
state exactly on `180235` and `180822`. On `180949` they differ on 26
blocks up to 26 s: the radio locked about 1.7 s earlier, because the
capture started mid-search. They agree after that.

**Every resync on these single-station captures was the same station.**
The pilot was found 8, 18, 22, 22 and 24 samples (of 960) from the held
lock, within 6.5 Hz. The resync treats anything more than 4 samples away
(`RADE_RESYNC_DA`) as a new station, so each time the lock was dropped,
the averages cleared and the new candidate went through confirmation. By
comparison, T-001's genuine changeovers moved 247 and 375 samples.

**Widening the window to 48 samples** (experiment, not committed)
removes every one of those resyncs, and the two-station capture still
switches. But it doesn't help: whole-engine decode is unchanged on
`180235` and `180822` and worse on `180949` (−63 against −45, same
invocation). On a multipath channel, a pilot that has moved tens of
samples really is a changed channel, and restarting the average helps.
**`RADE_RESYNC_DA` stays at 4.**

## T-005: when one antenna is much better, neither Sum nor Best reliably wins

Same three captures, plus T-001. Whole engine, decode-scored, frames in
sync. Arms and objectives in one invocation each (T-003):

| Capture | Arm 0 | Arm 1 | Sum | Best | Best's choice (blocks on arm 0 / arm 1) |
|---|---|---|---|---|---|
| `175445` (T-001) | 39 | 38 | −8 | −1 | 0 / 183 |
| `180235` | 131 | 103 | +0 | **−25** | 100 / 7 |
| `180822` | 106 | 45 | −16 | +0 | 66 / 0 |
| `180949` | 269 | 356 | **−45** | −30 | 56 / 184 |

(Sum and Best: synced frames against the better single antenna.)

- **`180949`** (arm 1 far better, fast multipath): every combination
  loses several sync periods. Averaging doesn't rescue Sum: −81, −45,
  −54, −64 and −36 at 0.2, 0.42, 1, 2 and 5 s, with no trend. The Sum
  weight wanders from −4.8 to +17 dB and all the way round in phase
  between 30 and 53 s. Best does better, but still loses 30, because it
  moves to the worse arm for about a quarter of the blocks.
- **`180822`** (arm 0 far better): Best keeps arm 0 throughout and loses
  nothing. Sum loses 16 (8 against the one-stream baseline).
- **`180235`** (arm 0 somewhat better): Sum is level, and Best *loses*
  25.
- **None of these captures has the two antennas close enough together
  for combining to add anything.** So what they measure is what the
  engine costs when it shouldn't combine, not what it gains when it
  should.

Open: a rule for when not to combine. Whether Best's choice could be
stickier, or Sum's weight tied more closely to the arm SNRs the
correlator already measures, needs captures where the arms are close
and captures where they aren't, scored in the same way.

## T-006: the antenna switch on ADC2 isn't visible as a clean step

**Capture.** `180949` (T-004, T-005). The operator switched ADC2's (arm
1's) antenna during the capture.

- **Nothing in the capture marks it.** The engine doesn't watch antenna
  selection, so there's no context change or reset.
- **The samples show a broadband dip on both arms, not a step on arm 1.**
  Both antennas' passbands fall 8–17 dB below their guard bands between
  about 9 and 13 s, and arm 1 comes up to +7 dB at 15 s.
- **The correlator's first lock was at 16.4 s,** after that. So the
  diversity result in T-005 is post-switch, and the capture can't show
  what the switch did to a held weight.

To see that, the switch needs to happen while the correlator is locked
on a steady station, and roughly when it happened needs to be said.

## T-007: a weak station neither antenna decodes

**Capture.** `divcap-20260930-180340.divc`: 7.122757 MHz DIGL, 0/0 dB,
0.42 s averaging, 40 s. A weak RADE V1 station on its own (operator).

Neither antenna decodes a frame, and the correlator never locks (one
candidate, which failed confirmation). The replay's lock state matches
the radio's. Like T-001's weak station, it's below where combining two
antennas could help.

## T-008: three RADE V2 captures, kept for a future V2 correlator

**Logged, not analysed.** `TEST` has no RADE V2 reference, so there is
nothing to replay them against yet. They're here so that work on a V2
correlation algorithm can start from them.

**Captures.** All three at 7.166 MHz DIGU, 192 kHz, 32768-point blocks
(171 ms), and every block the same settings: Window reference, RX filter
1000–2000 Hz (followed), Sum, 0.42 s averaging. No context changes.

| Capture | Length |
|---|---|
| `divcap-20260930-184835.divc` | 59.9 s (351 blocks) |
| `divcap-20260930-185337.divc` | 13.3 s (78 blocks) |
| `divcap-20260930-185725.divc` | 59.9 s (351 blocks) |

Operator's description: two RADE V2 stations in QSO on a crowded 40 m
band, on a path with a lot of multipath. The wideband (Window) tracker
was in use, mostly with a 1 kHz RX bandwidth. Both stations decoded in
the RADE V2 decoder, with low but positive SNRs of about 0 to 8 dB.

**What they offer.** Two stations taking turns, both decodable, on a
multipath channel in a crowded band: changeovers, fades and adjacent
interference in one set. Scoring will need a V2 decoder in the loop, as
`score_rade` does for V1 with librade.

## T-009: RADE V2 on the lower sideband, under strong SSB interference

**Logged, not analysed.** As with T-008, `TEST` has no V2 reference yet.

**Capture.** `divcap-20260930-192558.divc`: 7.190 MHz, recorded mode DIGL,
192 kHz, 16384-point blocks (12 Hz bins, 85 ms), 60.0 s. Every block the
same settings: FSK/Digital reference, RX filter −2000 to −1000 Hz, Sum,
0.42 s averaging. No context changes.

Operator's description: two RADE V2 stations in QSO, at times hammered by
strong SSB interference.

- **The signal is inverted.** RADE V2 is only valid on the upper
  sideband, so received on the lower sideband its spectrum is mirrored.
  A V2 correlator has to un-mirror it (or search both banks, as V1's
  does) before this capture can be used.
- **Otherwise a good test of discrimination.** A wanted digital signal
  with a strong, intermittent unwanted SSB signal in or beside the
  passband. That's the case for a tracker that locks to the wanted
  waveform rather than to whatever is loudest, and a baseline for how
  FSK/Digital's occupancy split copes with it.

## T-010 to T-012: three CW captures through the CW reference

**Captures.** All CWL, 192 kHz, 6 Hz bins (171 ms blocks), CW reference,
Sum, 0.22 s averaging, taken with LC-017 to LC-019 in.

| | Capture | Band | What (operator) |
|---|---|---|---|
| T-010 | `divcap-20260930-205652.divc` | 40 m, 7.0327 MHz | rapid-fire contest QSOs; filter widened from 800 Hz to 1 kHz at block 247 |
| T-011 | `divcap-20260930-205923.divc` | 20 m, 14.02–14.03 MHz | contest; the operator tunes throughout (68 frequency changes, 47 engine resets), the wanted signal mostly near the passband centre |
| T-012 | `divcap-20260930-210410.divc` | 30 m, 10.1295 MHz | a beacon: steady tone, then CW, then tone; noisy band, a reasonably weak signal. To the operator's ear it benefits from diversity |

The operator's impression: the correlator is doing its job.

**The replay is exact.** `run_ref --ref cw` with the recorded settings
matches the radio's recorded loop state on 350 of 350 blocks, once the
record's one-block lag is allowed for: a block's recorded state is the
one in force before that block was processed.

**Scores** (`score_cw.py`, against the better single antenna; CW is what
the radio ran, Window and FSK/Digital are replays of the same audio):

| | Segment | Arms (dB) | CW | Window | FSK/Digital | CW acts key-down / key-up |
|---|---|---|---|---|---|---|
| T-010 | blocks 0–246, 800 Hz | 47.6 / 48.0 | **+2.02** | +1.80 | +1.64 | 93 % / 15 % |
| T-010 | blocks 247–350, 1 kHz | 44.9 / 47.7 | **+1.08** | +0.47 | +0.22 | 82 % / 42 % |
| T-011 | blocks 0–102 | 34.9 / 35.6 | **−0.43** | −1.02 | −0.57 | 91 % / 50 % |
| T-011 | blocks 168–242 | 30.8 / 33.2 | +0.33 | **+1.34** | +0.88 | 70 % / 10 % |
| T-012 | whole capture | 19.2 / 17.0 | +1.63 | +1.14 | **+1.96** | 55 % / 3 % |

- **T-010: CW is the best of the three on both segments,** +1 to +2 dB
  over the better antenna. Strong signals (about 45 dB tone-to-noise),
  so this is combining gain on a good path, not rescue of a weak one.
  The tracker sat within 50 Hz of the passband centre on 88 % of the
  blocks it acted on.
- **T-011: tuning doesn't upset it.** After each of the 47 resets from
  retuning, CW had a weight again on the first or second block (median
  0.00 s, 90th percentile 0.17 s). Only two stretches between retunes
  are long enough to score, and they split: CW ahead on one, Window on
  the other, where CW acted on only 70 % of key-down blocks. Across the
  capture, the tracker was within 100 Hz of the passband centre on 69 %
  of the blocks it acted on (median offset +53 Hz), consistent with the
  operator tuning the wanted station to the centre and the tracker
  following it there.
- **T-012: the beacon gains 1.6 dB,** which fits what the operator heard.
  CW acts on only 55 % of the blocks with signal, because key detection
  (LC-018) treats the beacon's steady tone as a carrier: the weight is
  held through the tone and updated through the keying. FSK/Digital,
  which acts on 98 %, scores 0.3 dB more here. The steady tone is the
  one case where a carrier *is* the wanted signal.

**What it adds to AD-50's picture.** These are the first CW captures
taken with the CW reference as the radio's own. On strong contest
signals it's the best reference or level with the best; on a weak
beacon it gains, a little less than FSK/Digital, for a reason we know.
None of the three is marginal enough to settle the LC-012 floor or
LC-019's 0.2 s.

## T-013 to T-016: crowded 40 m LSB, the three Sum noise models

Four captures, 2026-10-01 16:22-16:28, taken on `test/noise-floor`: 40 m
LSB (7.121-7.141 MHz), Window reference following the RX filter, Sum.
A crowded band with overlapping signals; in each, the wanted station is
correctly tuned and is analog voice. T-016 (`162729`) had a notch in use
for periods.

| T | Capture | Averaging | What the radio ran (from its recorded weight) |
|---|---|---|---|
| T-013 | `162255` | 0.55 s | Weight frozen for the first third (Hold, or not applying); then **Old** |
| T-014 | `162444` | 0.27-0.55 s, moved | Ratio |
| T-015 | `162615` | 0.27-0.60 s, moved | Ratio |
| T-016 | `162729` | 0.60 s | Ratio; a notch from about 15 s on |

The capture records neither the Sum noise model nor the notch. The model
was found by replaying each one and comparing it with the weight the radio
applied, on the blocks where that weight moved: Ratio matches to 0.01-0.20
(relative error) where it ran, Old to 0.03 on T-013's last third. The
notch was found the same way: a steady heterodyne at 1676 Hz audio
(+18 dB over the passband median, in 68 % of blocks); with a notch at
-1676:100 the replay tracks the radio at 0.17 where it was 0.83 without
one. The 45 engine resets at 9.5-14.7 s are the notch being placed and
dragged (LC-013 restarts the statistics on every notch change).

**Scores** (`run_ref` with each model, recorded averaging taken from the
first block; dB against the better antenna; deterministic, three runs
identical). Guard = `score_wideband.py`; in-band = speech blocks against
the quietest 20 % of blocks in the passband.

| | Old guard / in-band | Ratio | Gap covariance | Radio as recorded |
|---|---|---|---|---|
| T-013 | −2.58 / −0.01 | −1.30 / **+0.40** | **−1.07** / +0.26 | −4.05 / −1.01 |
| T-014 | **−0.27** / **+0.93** | −0.41 / +0.70 | −0.41 / +0.89 | −0.40 / +0.34 |
| T-015 | **+1.74** / −0.31 | +1.41 / −0.15 | +0.83 / **+0.04** | +1.41 / −0.12 |
| T-016, no notch | +0.65 / +0.25 | +0.76 / +0.39 | **+1.16** / **+0.86** | +0.42 / +0.02 |
| T-016, notch -1676:100 | +1.00 | +0.71 | **+1.25** | |
| Mean (no notch) | −0.12 / +0.22 | +0.12 / +0.34 | +0.13 / +0.51 | |

- **The three are within about 0.5 dB on three of the four.** As on the
  39-capture set, the two scores disagree on which is ahead (T-015).
- **T-013 is where the noise measurement matters.** The arms are
  lopsided: arm 1's noise is 9.5 dB (quiet passband) to 12.7 dB (guard)
  below arm 0's. Ratio, from the bins outside the filter, sees that and
  weights arm 1 up (|w| +2.5 dB); Old's time minimum, on a band that is
  never quiet, does not (|w| −9.7 dB) and loses 1.3 dB on the guard
  score. That is the case the across-frequency floor was ported for.
- **Gap covariance is slightly ahead on the mean** here (+0.17 dB in-band
  over Ratio), all of it from T-016. Four captures; on the 39-capture set
  it was level with Ratio or worse. Not enough to bring it back; worth
  re-checking if more crowded-band captures come in.
- **The guard band is not noise here.** Passband over guard is only +1 to
  +11 dB on either antenna, because the band beside the passband holds
  other stations, 0.43-0.61 coherent between the antennas on T-014 and
  T-015. On this band the guard score measures adjacent-channel rejection
  as much as noise.
- **T-016 is the first on-air case for LC-013**: a steady interferer
  inside the wanted station's passband. With the notch, the loop acts on
  13.8 % of noise-only blocks instead of 49.7 %, and the noise-only
  coherence (95th percentile) falls from 0.67 to 0.35: between overs the
  loop had been fitting the weight to the heterodyne. Every model scores
  within 0.4 dB of its un-notched figure. The notch's exact width and
  on/off times are inferred, not known.

## T-017 and T-018: 20 m CW, a pileup and a filter sweep with keyclicks

Two captures, 2026-10-01 16:39-16:42, taken on `test/noise-floor`: 20 m
CWL, CW reference, Sum, 0.22 s, Sum noise set to Ratio.

- **T-017** (`163953`): a pileup of many stations, retuned 19 times
  (14.020125 to 14.020016 MHz); 1000 Hz filter.
- **T-018** (`164121`): one station with significant keyclicks, filter
  stepped 100, 50, 26, 50, 100 ... 1000 Hz and back down to 50 Hz.

**The Sum noise model does nothing on the CW reference.** CW takes its
noise ratio from its own off-tone bins (`div_cw_floor()`, LC-017), and the
outside-filter floor is updated only after the CW branch has returned.
Old, Ratio and Gap replays are bit-identical, and the replay reproduces
the radio's weight exactly (0.000 on 489 and 364 moving blocks).

**Yardstick.** `score_cw.py` needs off-tone bins inside the passband, so
it cannot score T-018 below about 400 Hz. Added here (scratch script): the
same tone-to-noise of the key-down spectrum, with the noise from bins
300-900 Hz from the tone. Those pass through the same weight and sit
clear of most of the click energy, which reads +10 to +20 dB over that
noise at 50-200 Hz from the tone during key-down. dB against the better
antenna, segment-length weighted:

| | CW as shipped (the radio) | Window, Old | Window, Ratio | Window, Gap | FSK/Digital |
|---|---|---|---|---|---|
| T-017 pileup | +1.39 | **+2.30** | +2.29 | +1.97 | +1.80 |
| T-018 sweep | +1.23 | +1.94 | **+2.05** | +1.93 | +1.22 |

**CW trails Window by about 0.8 dB here, and the cause is its noise
floor.** On T-018 the losses are concentrated:

- **50 Hz filter:** +0.60 and +0.04 dB, against +2.16 and +2.85 for
  Window. Rounded out to bins, the region is 6 bins, just enough for
  `DIV_CW_MIN_BINS`, so CW acts; but its off-tone floor (bins 4 or more
  from the tone) then rests on one or two edge bins full of keyclick
  sideband. The per-arm SNR reads +10 to +15 dB with the arms level, and
  the Sum weight runs to +17 to +20 dB. At 26 Hz CW holds as designed,
  but on the bad weight it inherited.
- **600 Hz, arm 0 in a 15 dB fade:** −0.53 against +1.85.

**Experiment (scratch build, not committed): CW's noise ratio from the
outside-filter floor** that Ratio already measures for Window:

| | CW as shipped | CW, outside-filter floor | CW, own floor needing ≥ 8 bins | Window, Ratio |
|---|---|---|---|---|
| T-017 | +1.39 | **+1.99** | +1.38 | +2.29 |
| T-018 | +1.23 | **+2.08** | +1.79 | +2.05 |
| T-018, the two 50 Hz segments | +0.60 / +0.04 | **+2.27 / +2.87** | +2.30 / +2.81 | +2.16 / +2.85 |
| T-018, 600 Hz fade | −0.53 | **+2.00** | −0.53 | +1.85 |

`score_cw.py`, where it can score, agrees: T-017's main segment +0.55 →
+0.98; T-018's wide segments within ±0.25. The outside-filter floor is the
one fix that covers both faults; requiring more bins only covers the
narrow filter. It is the across-frequency floor's clearest win so far,
and it only exists on this branch.

**A minimum width for CW's own noise region instead** (scratch builds; the
tone search stays inside the filter, only the off-tone floor is widened
to at least 300 or 600 Hz about the filter centre):

| | CW as shipped | min 300 Hz | min 600 Hz | own floor, ≥ 8 bins | outside-filter floor |
|---|---|---|---|---|---|
| T-018 | +1.23 | +1.55 | +1.69 | +1.79 | **+2.08** |
| T-018, the two 50 Hz segments | +0.60 / +0.04 | +0.69 / +2.71 | +1.29 / +2.81 | +2.30 / +2.81 | **+2.27 / +2.87** |
| T-018, 600 Hz fade | −0.53 | −0.53 | −0.59 | −0.53 | **+2.00** |
| T-017 | +1.39 | +1.38 | +1.38 | +1.38 | **+1.99** |

It helps only the narrowest filters, and not fully. The fade, the wide
segments and the pileup (a 1000 Hz filter, already wider than the
minimum) are unchanged. Bins near the tone carry the station's own keying
sidebands and clicks, which scale with each antenna's signal, so a floor
taken there measures the signal ratio as much as the noise ratio; it
needs to be taken well away from the tone, which the outside-filter floor
is (the central 80 % of the DDC span less the filter and 1 kHz either
side, about 150 kHz at 192 kHz).

## T-019 to T-023: RADE V2 on 7.087 MHz LSB, four captures and a binaural WAV

**Logged, not analysed.** Taken 2026-10-05 on `test/binaural-agc-link`,
for the work on a diversity-capable RADE V2 receive chain. `TEST` still
has no V2 reference, so nothing here is replayed yet. The files are in
`captures/` and `wav/`, which git ignores; this entry is the record.

**Captures.** All four at 7.087 MHz, recorded mode DIGL, 192 kHz,
16384-point blocks (85 ms), RX filter −2000 to −1000 Hz. Settings read
from the first block of each file; the later blocks were not checked for
changes. Each has the ear recorder's pair beside it
(`ears-<stamp>.wav` / `.csv`, pre-AF, 16-bit, 48 kHz).

| | Capture | Length | Reference recorded |
|---|---|---|---|
| T-019 | `divcap-20261005-162647.divc` | 60.0 s (703 blocks) | FSK/Digital |
| T-020 | `divcap-20261005-162757.divc` | 60.0 s (703 blocks) | FSK/Digital |
| T-021 | `divcap-20261005-163038.divc` | 33.3 s (390 blocks) | FSK/Digital |
| T-022 | `divcap-20261005-163117.divc` | 60.0 s (703 blocks) | Window |

Operator's description: RADE V2 signals received on the **lower
sideband**. The operator did not describe the stations or the
conditions beyond that; nothing was measured here about decode or SNR.
Like T-009, a V2 correlator has to un-mirror the signal (or search both
banks) before these can be used.

**T-022 holds an attenuator step, the first record of Balance ATT.**
At block 274 (t = 23.4 s, 39 % in) ADC1's attenuator went from 0 to
14 dB in one step; ADC2 stayed at 0 dB throughout. From the file:

| | before (20 blocks) | after (from 4 blocks on) |
|---|---|---|
| arm 0 block power | −44.7 dB | −58.9 dB (−14.2) |
| arm 1 block power | −61.0 dB | −60.8 dB |
| arm 0 − arm 1, block power | 16.3 dB | 1.9 dB |
| arm 0 − arm 1, outside-filter floor\* | 14.4 dB | 0.1 dB |

\* Not the engine's own value, which the file does not record: rebuilt
here as the 10th percentile of the Hann-windowed power in the bins
between 3.5 and 70 kHz from the dial, per arm. It reproduces what
`div_noise_floor_update()` is meant to give closely enough to compare
before and after, not to quote to a tenth of a dB.

- The floor difference before the step (about 14.1–14.4 dB over the 20
  blocks) is what a floor-only Balance ATT reads, and 14 dB is what was
  applied; the residual after is 0.1 dB. Arm 0 fell by the amount of the
  step, so it was band-noise limited at 14 dB. That the whole-block
  powers are 16.3 dB apart against a floor 14.4 dB apart says arm 0 also
  carried more signal.
- The file does not say who made the step (button or hand); the
  operator described it as auto attenuation.
- The engine's weight: in all 703 blocks the loop was **holding** (the
  recorded holding flag; coherence median 0.02, maximum 0.78) and the
  weight takes only two values, **+0.46 dB / 76°** before the step and
  **−13.54 dB / 76°** after. So the loop never moved the weight in this
  capture, and the 14.00 dB change at block 274 is exactly the rescale
  in `diversity_auto_att_changed()`. Arm 0 was ADC1 (no swap): arm 0's
  power fell, so the rescale's sign (weight down when arm 0 is
  attenuated) agrees with the data for that case. The swapped case
  (RX1 on ADC2) is still not covered by any capture.
- Block 274 itself has arm 0 only about 1 dB down: the first block
  recorded with the new setting is mostly pre-step, as the step lands
  mid-block. The statistics were reset by the change (coherence 0.00 at
  274), as `div_context_changed()` is meant to do.

`captures/ears-20261005-161154.{wav,csv}` is also there from earlier the
same day, with no capture beside it and no description.

**T-023: the binaural WAV.**
`wav/20261005-162914_7087.000kHz_DIGL_div-per-ear.wav` (and its `.csv`):
the WAV button's recording, RX1's output as handed to `audio_write()`
before the AF gain, 16-bit, 48 kHz, 72.2 s, presentation `div-per-ear`
(Antenna per ear: arm 0 to the left ear, arm 1 to the right). No `.divc`
was recorded beside it, so it cannot be tied to a capture block for
block.

Operator's description: binaural RADE V2 on LSB. **After demodulation the
audio is no longer inverted**, unlike the I/Q (T-009). This is the
operator's statement; `ears.py` does not test it, and why it is so has not
been traced.

Measured with `ears.py` on the first 40 s of the printed segments: the
two ears are aligned (`rx1_cnt` 1024 throughout, 0 of 13539 blocks
dropped); the left ear sits at about −17.7 dBFS RMS and the right at about
−33 dBFS, 15 dB apart; the L/R cross-correlation is weak (mostly
|r| < 0.2) with a scattered lag and both signs, so the two arms' audio does
not line up in a single segment of this recording. That is a measurement
of this file, not a finding about the antennas.

**What they offer.** A V2 signal on the sideband that mirrors it, from
two antennas at once, with a ready-made per-ear audio reference for a
receiver chain that works after demodulation as well as on the I/Q.

## T-024 to T-027: RADE V2 on 7.0879 MHz USB, two captures and two binaural WAVs

**Logged, not analysed.** Taken 2026-10-05 (17:04-17:26) on
`test/binaural-agc-link`; like T-019 to T-023, for the diversity RADE V2
receive chain, and in `captures/` and `wav/` (git ignores both).
Unlike those, **upper sideband**: recorded mode DIGU, so the I/Q is not
mirrored.

| | File | Length | Recorded |
|---|---|---|---|
| T-024 | `divcap-20261005-170413.divc` | 60.0 s (703 blocks) | Window, filter +1000 to +2000 Hz |
| T-025 | `divcap-20261005-171800.divc` | 60.0 s (703 blocks) | Window, filter +1000 to +2000 Hz |
| T-026 | `wav/20261005-171023_7087.900kHz_DIGU_div-per-ear.wav` | 235.0 s | per-ear |
| T-027 | `wav/20261005-172359_7087.900kHz_DIGU_div-per-ear.wav` | 127.4 s | per-ear |

The captures: 192 kHz, 16384-point blocks, settings from the first block
only. **ADC1's attenuator reads 15 dB and ADC2's 0 dB at the start of both**,
i.e. the arms were already attenuated when recording began. No operator
description beyond RADE V2.

The WAVs are the WAV button's recording (pre-AF, 16-bit stereo, 48 kHz,
presentation `div-per-ear`, CSV mode 1 on both receivers throughout).
Level over 0.5 s segments:

| | L mean | R mean | L − R mean (sd) | range of L − R |
|---|---|---|---|---|
| T-026 | −15.5 dBFS | −16.9 | +1.3 (3.2) | −5.1 to +9.7 |
| T-027 | −14.8 dBFS | −18.3 | +3.5 (3.0) | −2.5 to +10.0 |
| T-023 (for comparison) | −17.7 | −32.8 | +15.1 (0.8) | +13.8 to +17.8 |

**Is the AGC linked in them? Consistent with it, not shown.** The file
does not record the link. In all three per-ear WAVs the louder ear holds
near one level (spread 0.6-2 dB over 0.5 s segments) while the quieter ear
moves more (1-3 dB), which is what a shared gain driven by the stronger arm
gives and not what two independent AGCs give. In T-026 and T-027 the two
ears also swap which is louder (L > R in 58 % and 87 % of the segments).
Two independent AGCs could produce something like it if one arm sat below
its threshold, so this is evidence from the level pattern only. A WAV
beside a capture would settle it: the ear level ratio would follow the
arms' power ratio with a shared gain and sit near 0 dB without.

**Discarded.** Three files taken in the same session were not binaural and
were deleted on 2026-10-05, with their CSVs: `wav/20261005-170548_7087.900kHz_DIGU_div-sum.wav`
(presentation `div-sum`: summed, left identical to right) and
`captures/ears-20261005-170413.wav` and `ears-20261005-171800.wav` (the ear
recorder's files beside T-024 and T-025: CSV mode 0, summed, left
identical to right). The two `.divc` captures were kept.

## T-028 to T-035: RADE V2 on 160 m (1.984 MHz USB), three captures and five binaural WAVs

Taken 2026-10-05 (22:30-23:19) on `test/binaural-agc-link`, for the diversity
RADE V2 receive chain and for later dual-channel equalisation work. Recorded
mode DIGU; the I/Q is mirrored as on the other USB captures, and
`score_radev2` decodes it with the passband's rule. Operator's description:
two stations on a noisy, difficult 160 m path with significant multipath. The
captures do not say which station is which.

| | File | Length | Recorded |
|---|---|---|---|
| T-028 | `divcap-20261005-224721.divc` | 60.0 s (703 blocks) | Best, Band ref, filter +1000 to +2000 Hz; ADC1 ATT 20, ADC2 ATT 1 |
| T-029 | `divcap-20261005-230621.divc` | 60.0 s | Sum, Digital ref, +750 to +2250 Hz; ADC1 ATT 16 (steps to 14, 0, 19 at 14.9, 15.0 and 28.0 s), ADC2 ATT 0 |
| T-030 | `divcap-20261005-231840.divc` | 60.0 s | Sum, Digital ref, +750 to +2250 Hz; ADC1 ATT 19, ADC2 ATT 0 |
| T-031 | `wav/20261005-223054_1984.000kHz_DIGU_div-per-ear.wav` | 259.9 s | per-ear |
| T-032 | `wav/20261005-224247_1984.000kHz_DIGU_div-per-ear.wav` | 233.0 s | per-ear |
| T-033 | `wav/20261005-225440_1984.000kHz_DIGU_div-per-ear.wav` | 184.8 s | per-ear |
| T-034 | `wav/20261005-230729_1984.000kHz_DIGU_div-per-ear.wav` | 193.6 s | per-ear |
| T-035 | `captures/ears-20261005-230621.{wav,csv}` | 60.1 s | per-ear, **beside T-029** |

**Discarded, not binaural** (deleted 2026-10-05 with their CSVs):
`wav/20261005-230604_1984.000kHz_DIGU_div-sum-diff.wav` (presentation
`div-sum-diff`: a sum and a difference, not an ear per arm) and
`captures/ears-20261005-224721.wav` and `ears-20261005-231840.wav` (the
ear recorder's files beside T-028 and T-030: CSV mode 0, summed, left
identical to right). `ears-20261005-174433.{wav,csv}` (1.1 s, digital
silence, mode 1) went too. Its capture `divcap-20261005-174433.divc` (14
blocks, CW reference) is a stub and is not RADE; it is left in place.

**Decoded (`score_radev2`, rade_c V2, one fixed input gain 78-81 dB).** Per
stream over the minute: CP SNR over the detector-on symbols (dB in 3 kHz)
and mean decoded |aux|. `radio` is what the operator heard, `u6` the blind
scalar weight with no noise term (`--blind u6=6,u`), `c6` the same with the
cyclic-prefix noise term.

| | arm0 | arm1 | radio | c6 | u6 | better arm's median \|aux\| |
|---|---|---|---|---|---|---|
| T-028 CP SNR / \|aux\| | 0.62 / 0.889 | −1.59 / 0.797 | −1.51 / 0.829 | 0.65 / 0.897 | 0.33 / 0.886 | 0.98 |
| T-029 | 3.38 / 0.950 | −3.17 / 0.765 | −0.15 / 0.877 | 3.28 / 0.934 | 3.37 / 0.947 | 0.99 |
| T-030 | 9.30 / 0.983 | −2.28 / 0.818 | 6.28 / 0.968 | 9.79 / 0.979 | 9.80 / 0.983 | 1.00 |

- **Arm 0 is the better arm in all three, and on T-029 and T-030 by a wide
  margin** (|aux| 0.95 and 0.98 against 0.77 and 0.82; CP SNR 6.5 and 11.6 dB
  apart; T-028 is closer, 2.2 dB). Per-bin selection with hindsight adds 0.019
  to arm 0 on T-028, 0.002 on T-029 and 0 on T-030, so on these three there
  is little for any combiner to take from arm 1.
- **The radio's combination is worse than arm 0 alone in all three**, by
  0.032 to 0.073 in |aux| and by about 3 to 4 dB of CP SNR on T-029 and
  T-030. The blind scalar weight with the noise term is 0.016 (T-029) and
  0.004 (T-030) below arm 0 on |aux|; without it, 0.003 and 0. On CP SNR the
  paired comparison puts the noise-term weight 0.63 dB below arm 0 on T-029
  and 0.18 dB below on T-030, and the one without 0.24 dB below and 0.009
  above. On T-028 neither beats arm 0 by more than the measures resolve
  (+0.001 and −0.008 on |aux|). Each is one capture, and the blind weights
  beat arm 0 on none of them.
- **What the applied weight was** (`live_cos/sin`, per block). T-029 and
  T-030: the weight is constant in phase (142.8°, sd 0°) for the whole minute
  and its magnitude changes only with the ATT steps (T-030 0.62 throughout;
  T-029 0.88, 1.1, 5.53, 0.62). `live_locked` is 0 in every block of all three.
  The loop's own answer (`live_track_gain/phase`) did move in T-030 (−5 to +3
  dB, phase wandering), so what the loop computed was not what was applied.
  Why is not traced: the recording does not say whether the loop was running
  or the weight was a manual one. T-028 (Band reference, Best): the track gain
  is at its +20 dB limit in every block, and the applied weight is 8.3 to 10 in
  magnitude, i.e. the radio was on arm 1 nearly alone, and arm 1 is the worse
  decoder (0.797 against 0.889), though its in-band power is higher after
  the attenuators (4.7 dB over the passband, by `score_radev2`'s blind line).
  The CP SNR is known to rank multipath wrongly (V2-F2), and a power
  measure is not a decode measure.

**What the channel looks like, for the equaliser question.** Measured on the
arms' spectra (4096-point segments, 47 Hz bins, over the V2 carriers
1062-1875 Hz mirrored), with the ATT steps removed. These describe the
captures; they are not decoder results.

| | arm0 − arm1 at the antennas (mean, sd) | in-band power spread over a 171 ms block, arm0 / arm1 (sd) | spectral ripple across the carriers, arm0 / arm1 (1.4 s mean, sd of dB) | phase of arm1/arm0 across the band (power-weighted sd) |
|---|---|---|---|---|
| T-028 | +15.9 dB (2.4) | 2.4 / 2.1 dB | 3.4 / 3.9 dB | 36° median, 68° at p90 |
| T-029 | +21.8 dB (2.5) | 2.1 / 2.5 dB | 2.9 / 2.3 dB | 58° median, 89° at p90 |
| T-030 | +26.8 dB (2.5) | 1.2 / 3.1 dB | 3.5 / 2.8 dB | 42° median, 85° at p90 |

- The arm 0 antenna is 16 to 27 dB stronger than arm 1's at the
  receiver on this band, in-band, by the recorded ATT values. The
  two arms' power series correlate weakly to moderately (r +0.40 to
  +0.63, 85 ms blocks), so most of the 1 to 3 dB block-to-block movement is
  shared. The phase between the arms is not flat across the V2 band: a single
  scalar cannot co-phase the whole passband in a window, and that spread (a
  few tens of degrees in the median window, up to 90° at p90) is what a
  per-carrier weight could recover. How much of it is the signal's channel
  and how much estimation noise on a weak arm 1 is not separated.
- **Correlated noise.** The two arms' noise is partly coherent. Outside the
  V2 band (−4000 to −2000 Hz and −1000 to 0 Hz in the mirrored spectrum),
  the coherence over 8-block windows, in 250 Hz bands, has a median of 0.44
  to 0.70 on T-028, 0.35 to 0.63 on T-029 and 0.27 to 0.73 on T-030, against
  the roughly 0.1 an estimate of this size gives for independent noise. That
  could be a second kind of benefit for a dual-channel filter (cancelling
  what the arms share, as Null does) beside the signal's multipath, if it is
  noise and not a common spur or a signal. What produces it was not traced.
- **Fades.** Per-10 s CP SNR on arm 0 moves by 4 to 7 dB inside a minute
  (T-028: −2.3 to +2.0; T-029: −0.5 to +6.1; T-030: +5.0 to +11.3), and on T-028 at 10-20 s both
  arms are poor at once (arm 0 −2.3, arm 1 −1.9) and the blind weight gets
  −1.7, no better: a combiner cannot recover a fade the arms share.
- **Multipath is suggested here, not isolated.** The inter-arm phase spread,
  the ripple and the SNR estimate disagreeing with the decode (T-028) all fit
  it. The captures cannot separate multipath from two stations on the channel
  or from interference; nothing here measured a delay spread.

**The WAVs (T-031 to T-035).** The WAV button's recording, per-ear (arm 0 to
the left ear, arm 1 to the right), CSV mode 1 throughout, level over 0.5 s
segments:

| | Length | L mean | R mean | L − R mean (sd) | range of L − R | louder-ear sd / quieter-ear sd |
|---|---|---|---|---|---|---|
| T-031 | 259.9 s | −18.6 dBFS | −22.2 | +3.5 (3.4) | −9.2 to +9.0 | 3.3 / 2.8 |
| T-032 | 233.0 s | −22.0 | −23.7 | +1.7 (3.4) | −9.6 to +11.3 | 2.9 / 2.3 |
| T-033 | 184.8 s | −21.4 | −19.8 | −1.6 (4.2) | −10.9 to +7.2 | 2.2 / 2.6 |
| T-034 | 193.6 s | −21.4 | −19.7 | −1.7 (3.5) | −9.2 to +6.2 | 2.0 / 1.9 |
| T-035 | 60.1 s | −19.0 | −26.2 | +7.1 (7.2) | −2.1 to +22.8 | 1.6 / 6.1 |

**T-035 settles the shared-AGC question for T-029**, which T-026 could not:
the ear recorder's file sits beside a capture. The ears' L − R level, taken
per 85 ms block, against the capture's in-band arm 0 − arm 1 power after
the attenuators (what the DDC saw), correlates at **r = 0.999** (1 s smoothing, at an
offset of one block), with a slope of **0.96**, and within each attenuator state
alone (steps skipped) at r 0.96 to 1.00 with slopes of 0.83 to 0.88 (1 would be one shared gain
following the arms' ratio, 0 two independent AGCs). By attenuator state: ATT
0, 13.1 s, arms +21.0 dB and ears +20.1 dB; ATT 16, 14.9 s, +7.2 and +6.6;
ATT 19, 31.8 s, +2.5 and +2.2. So on this capture the ears' ratio is
the arms' ratio, to within 1 dB. The recording does not store the link
setting, so this shows the ears behave as one shared gain and not that the
button was on. The consequence for listening: with the gain driven by the
stronger arm the weaker arm keeps its level against the stronger, so in T-029 the
right ear (arm 1, the poor decoder by 6.5 dB CP SNR) is only 2 to 7 dB below the left for most
of the minute. T-031 to T-034 have no capture beside them and cannot be
checked the same way; their L − R sd of 3-4 dB and the ear swap (L > R in 82, 70,
40 and 35 % of segments) say only that the arms trade places over minutes.

**What they offer.** Three one-minute RADE V2 captures where arm 0 is a
good receiver and arm 1 a poor one (6.5 and 11.6 dB CP SNR apart on T-029 and T-030), with a Sum that,
as applied, is worse than arm 0 alone; one capture (T-028) where the radio
picked the arm that decodes worse; and a per-ear recording tied block for
block to a capture. For equalisation work: the spread of inter-arm phase
across the band and the coherent noise are measured above, and a decode-based
test of a per-carrier weight (the oracle ladder in `radev2_oracle.py` on the
`test/radeV2-correlator` branch, with a frequency-dependent weight) has not
been run.

## Capture practice, from T-001 to T-012

Captures are started from the Capture button, so the note field in the
file stays empty. The operator's description of each capture is recorded
here when it's ingested. Beyond that, the measurements are what count.

- **Capture signals that are marginal but decodable on at least one
  antenna.** Only there can combining change the decode. T-001's weak
  station and T-007 are below it; T-005's strong signals are above it,
  on one arm.
- **Start before entering diversity** (as T-001 did), so the replay
  starts cold with the radio and reproduces it exactly.


## T-019: the Averaging time, swept over the capture set

**What.** Every wideband capture of 10 s or more (Window, Carrier and
FSK/Digital by the reference it was recorded on: 75, of which 70 scored)
through `run_ref` on `TEST` at `8b13f572`, at 0.2, 0.5, 1, 2, 4, 6, 8 and
10 s: Sum, flat weighting, Min coherence 0.20 (Window) or 0.30 (Carrier,
Digital), Follow RX Filter, the capture's own transform size, 600 runs.
Scored by `score_wideband.py`, the split-guard passband SNR against the
better single antenna ("vs arm"), over the whole capture, cold start
included (it is the same for every row of a capture). 13 RADE V1 captures
through the same engine at 0.2 to 10 s (`--pace 20000`, four at a time),
scored on decode by `score_rade`: synced frames against the better arm.
Drivers: `test/diversity/devtools/py/sweeps/` (LT-023).

**Why.** The slider ran to 30 s, and the question was whether anything
above about 6 s is worth having.

### Wideband, Sum: change against 6 s, in dB

| Averaging | Mean | Better by > 0.1 | Worse by > 0.1 |
|---|---|---|---|
| 0.2 s | +0.14 | 42 | 17 |
| 0.5 s | +0.12 | 36 | 17 |
| 1 s | +0.10 | 35 | 14 |
| 2 s | +0.12 | 33 | 13 |
| 4 s | +0.06 | 13 | 9 |
| **6 s** | 0 | | |
| 8 s | −0.04 | 7 | 12 |
| 10 s | −0.05 | 13 | 23 |

By reference (shorter than 6 s against 6 s; 10 s against 6 s):

- **Window, 37 captures:** +0.30 / +0.23 / +0.21 / +0.18 dB at 0.2 / 0.5 /
  1 / 2 s; 10 s −0.02 (better on 4, worse on 14).
- **Carrier, 6 captures:** +0.45 / +0.42 / +0.41 / +0.29 dB; 10 s −0.12.
- **FSK/Digital, 27 captures** is the exception: 0.2 s averages −0.14 dB
  with a worst case of −3.49 dB (13 better, 10 worse); 2 s is +0.02 (13
  better, 7 worse); 10 s −0.08. It wants about 2 s or more.

**What a cap at 6 s costs.** Taking each capture's best value up to 10 s
instead of up to 6 s gains +0.04 dB on average. Three captures gain more
than 0.3 dB: `122843` (+1.16, 10 s), `231724` (+0.64, FSK/Digital) and
`122632` (+0.56, 10 s). `122843` and `122632` are the two 17 m captures
where Finding 42 says Sum should not be running at all.

### RADE V1, decode: synced frames against the better arm

Mean change against 6 s over 13 captures: +1.9, +1.2, +0.3, +2.0, +0.5 and
+0.1 frames at 0.2, 0.5, 1, 2, 4 and 10 s. No trend: the per-capture
figures move by a few frames either way (`165826` +4 at 0.2 s and −8 from
4 s; `234624` +13 to +22; `180949` loses at every setting, least at 10 s).
10 s beats 6 s by more than 5 frames on 2 captures and is worse on 1; the
best value up to 10 s over the best up to 6 s is worth 1.0 frame.

**What it supports.** The slider's top at 6 s (LC-050). It does not say
that 6 s beats 10 s, only that nothing measured gains from more.

**Not covered.** Null (Findings 18 and 21 find shorter better), CW, Best.
One run per cell; RADE replays repeat to a few frames. The sweep is on
`TEST`'s engine, which has the gate floor (LC-012), flat weighting and the
noise-floor Sum weight that the feature-branch sweeps lacked.

## T-020: the bin width against the Averaging time

**What.** The 54 scored of the 60 wideband captures of 20 s or more at
192 kHz, each through `run_ref --resolution` at 24, 12, 6 and 3 Hz and
0.5, 2 and 6 s (720 runs), same settings as T-019. `run_ref` writes one
weight per engine block, so the weights are resampled onto the capture's
block grid before `score_wideband.py` (the latest engine row finished by
the end of capture block k becomes row k; the scorer applies it one block
late as usual). That alignment is new in this sweep and was not checked
against a native-resolution run. Sum only.

**Result: change against 12 Hz at the same averaging, mean dB (captures
better / worse by more than 0.1 dB).**

| Averaging | 24 Hz | 6 Hz | 3 Hz |
|---|---|---|---|
| 0.5 s | +0.07 (17 / 10) | 0.00 (13 / 17) | −0.12 (13 / 28) |
| 2 s | +0.04 (18 / 9) | +0.03 (15 / 16) | −0.11 (13 / 30) |
| 6 s | −0.03 (16 / 7) | +0.02 (15 / 12) | −0.21 (11 / 26) |

- **3 Hz is behind 12 Hz at every averaging time**, including 6 s, and on
  Window by 0.24 to 0.35 dB (worse on about 20 of 30). More averaging does
  not make narrower bins pay on Window or Carrier.
- **24 Hz** is +0.08 dB on Window at 0.5 s (9 / 4) and level or slightly
  behind later. Carrier (4 captures) is +0.39 dB at 2 s, too few to say.
- **FSK/Digital** (20 captures) is the one reference where finer bins
  sometimes help: 3 Hz +0.18 dB at 2 s, 6 Hz +0.22 dB at 6 s (9 better,
  3 worse). That fits its occupancy split needing resolution.
- **Mapped, "24 Hz at 0.5 s, 12 Hz in between, 6 Hz at 6 s"** against a
  fixed 12 Hz: +0.08 dB at 0.5 s and +0.02 dB at 6 s. Nothing measurable
  in SNR; what the mapping buys is the block period matching the average
  (a 171 ms block is longer than a 0.2 s average) and resolution where a
  reference tracks a narrow feature, neither of which this scores.

**What it supports.** Retiring 3 Hz and the 24 Hz bins (LC-051, now
reached only through Auto). Auto (LC-052, LC-053) is a hypothesis built on
the timing argument, not on these numbers. **Not covered:** Null (Findings 42 and 43: coarse bins win by
0.4 to 6 dB), CW keying (a long block smears the elements; LC-018's key
detection compares block peaks), other sample rates.

## T-021: Auto's thresholds, tested against fixed 12 Hz

**What.** The dense sweep behind LC-052's thresholds: 72 wideband captures
(Window 40, Carrier 6, FSK/Digital 26; 20 s or more, at 192 kHz or below)
through `run_ref` on `test/auto-bins` at 24, 12 and 6 Hz, Sum at 0.2, 0.3,
0.5, 0.7, 1, 3, 5, 5.5 and 6 s and Null at 0.2, 0.5, 1, 3 and 6 s (3024
runs), flat weighting, Follow RX Filter. Scored with
`sweeps/score_dense.py`: Sum as the split-guard SNR against the better
antenna, Null as the passband power against arm 0 alone (more negative is
deeper), each engine's weights resampled onto the capture's block grid. The
captures are split by fade rate (the correlation of the inter-arm ratio at
1 s: fast under 0.66, mid under 0.95, slow above). Intervals are bootstrap
95 % over captures. `sweeps/agg_dense.py` prints it all. **These are the
captures the thresholds were chosen on, not a held-out set.**

**Criterion, set before the run:** Auto no worse than fixed 12 Hz by more
than 0.25 dB (the mean over captures).

### Sum: Auto passes, and the 24 Hz tier is barely there

Auto against 12 Hz, all 72 captures: +0.06 / +0.05 / +0.01 dB at 0.2 / 0.3
/ 0.5 s, exactly 0 from 0.7 to 5 s (it is 12 Hz), and 0.00 [−0.11, +0.11]
at 5.5 and 6 s. No setting is below −0.25 on the mean. The edges:

- **24 Hz on Window up to 0.5 s:** +0.12 / +0.08 / +0.02 dB at 0.2 / 0.3 /
  0.5 s, every interval including zero. Mid-fade captures gain most (24 Hz
  +0.20 to +0.25 dB from 0.2 to 1 s, intervals above zero from 0.5 s to
  1 s); fast-fade captures gain nothing (−0.05 at 0.5 s).
- **6 Hz above 5 s is the weak tier.** Window loses 0.14 to 0.16 dB there
  (interval to −0.30), mid-fade captures −0.12, and the worst single
  captures lose 2.05 dB (`000209`) and 0.9 dB (`001054`). Only FSK/Digital
  gains (+0.16 to +0.18 dB, interval above zero) and Carrier (+0.29, six
  captures, interval across zero).

### Null: 24 Hz wins everywhere; the 6 Hz tier loses

Against 12 Hz, all 72: 24 Hz **+0.19 to +0.25 dB at every averaging time**
with intervals clear of zero (+0.06 at the lowest); 6 Hz **−0.23 to
−0.32 dB**, intervals clear of zero. Auto gives 24 Hz only on Window up to
0.5 s (+0.19 / +0.14 dB overall, +0.35 / +0.25 on Window), so it forgoes
about 0.2 dB from 1 s up, and at 6 s it gives 6 Hz: −0.24 dB overall (just
inside the criterion), **−0.39 dB on FSK/Digital (fails it)**, and the
worst captures lose 4.65 dB (`112151`, FSK/Digital) and 2.94 dB (`001054`).

### What it says about the thresholds

- **Pass:** Auto is within criterion on Sum everywhere and on Null up to
  5 s. Nothing at 5 s or under is worse than −0.1 dB on average.
- **The edge is the 5 s tier.** Above it Null loses 0.24 dB (0.39 on
  Digital) and Sum on Window 0.16 dB, with single captures losing 2 to
  4.6 dB; the gains are Digital and Carrier Sum only.
- **The other edge is 24 Hz's reach.** It helps Null everywhere and Sum up
  to about 1 s (+0.10 dB overall at 1 s, interval above zero), but Auto
  stops at 0.5 s and only on Window.
- **A candidate policy,** worth trying and not yet adopted: 24 Hz up to 1 s
  on Window, Carrier and FSK/Digital (CW and RADE V1 stay at 12 Hz), 12 Hz
  above, and no 6 Hz tier. On this data that is Sum +0.09 / +0.05 / +0.06 /
  +0.06 / +0.10 dB at 0.2 to 1 s and exactly 0 from 3 s; Null +0.25 / +0.19
  / +0.20 dB at 0.2 / 0.5 / 1 s and 0 from 3 s; no tier below zero on the
  mean. Its worst single captures at 24 Hz are −0.9 dB Sum (`111852`) and
  −1.25 dB Null (`122632`, a 17 m capture where Finding 42 says the loop
  should not be running). It was picked after looking at this data, so it
  needs captures it was not chosen on.

### Sample rates: where the edges are

Block period depends on the bin width alone, but which widths exist depends
on the rate (`DIV_MIN_NFFT` 2048, `DIV_MAX_NFFT` 65536):

| Rate | 24 Hz asks for | 12 Hz | 6 Hz |
|---|---|---|---|
| 48 kHz | 23.44 (n 2048) | 11.72 | 5.86 |
| 96, 192, 384 kHz | 23.44 | 11.72 | 5.86 |
| 768 kHz | 23.44 | 11.72 | **11.72** (6 Hz unreachable) |
| 1536 kHz | 23.44 | **23.44** | **23.44** (only one width exists) |

Auto therefore needs nothing special up to 384 kHz. At 768 kHz the 6 Hz tier
is the same as 12 Hz, and at 1536 kHz every tier is 23.44 Hz, as it was
before (a 12 Hz request there was also granted as 23.44 Hz). A 6 Hz tier,
if kept, is dead above 384 kHz. At 1536 kHz a 100 Hz CW filter holds too few
bins either way (LC-029). Only one capture here is above 192 kHz, and none
at 96, 384 or 768 kHz.

**Not covered.** CW (not swept: nobody runs CW at a 6 s average), RADE V1
(Auto leaves it at 12 Hz), Best, and a held-out set.

### T-021, adopted: the policy as now in LC-052

The candidate above was adopted as `diversity_auto_bin_policy()` on
`test/auto-bins` (24 Hz up to 1 s on Window, Carrier and FSK/Digital; 12 Hz
otherwise; no 6 Hz tier). **Revised after the held-out captures below:
FSK/Digital is out of the 24 Hz tier.** The table here is the first version. The same 72 captures through the engine as the radio runs it
(`run_ref --resolution auto`, 1008 runs) give the numbers predicted from
the fixed-width cells, and **exactly** them: the largest difference between
the engine's Auto and the cell the policy names is 0.00 dB. Against fixed
12 Hz, mean gain with the 95 % interval, and the worst capture:

| Averaging | Sum | worst | Null | worst |
|---|---|---|---|---|
| 0.2 s | +0.09 [−0.03, +0.21] | −0.93 | +0.25 [+0.14, +0.38] | −0.99 |
| 0.5 s | +0.06 [−0.03, +0.16] | −0.91 | +0.19 [+0.11, +0.28] | −1.02 |
| 1 s | +0.10 [+0.01, +0.21] | −0.89 | +0.20 [+0.10, +0.30] | −1.25 |
| 3 s and up | 0.00 (it is 12 Hz) | 0 | 0.00 | 0 |

The criterion (Auto no worse than 0.25 dB below fixed 12 Hz) holds with
room: the lowest lower bound is −0.06 dB. Individually, 6 to 11 captures of
72 are worse than 0.25 dB at the 24 Hz averaging times (3 to 5 on Null).
This is not a held-out result: the policy was chosen on these captures.

### T-021, what was still needed (before the held-out captures below)

Captures taken for the purpose, 192 kHz, two antennas, with the operator's
description of the conditions in the findings (the recorder writes the
settings):

1. **Mid-fade SSB, Window, 0.2 to 1 s: 10 captures** (40 m and 20 m evening
   QSOs through multipath; inter-arm ratio correlation at 1 s of 0.66 to
   0.95). This is where 24 Hz gained most (+0.2 to +0.25 dB Sum, +0.3 Null).
   Expect Sum +0.1 to +0.25 dB and Null +0.2 to +0.35 dB over 12 Hz. It
   closes the main claim.
2. **Fast-fade SSB, Window: 8 captures** (20 m near the MUF, 17 m and 15 m;
   correlation under 0.66). 24 Hz gave nothing on Sum here (−0.05 dB) and
   +0.34 dB on Null at 0.2 s only. Expect Sum −0.1 to +0.1 dB and Null 0 to
   +0.3 dB, never worse than −0.25 on the mean. It closes the risk that the
   gain is only on the captures that happened to be mid-fade.
3. **AM broadcast, Carrier: 12 more captures** (49, 31 and 25 m in the
   evening, strong and weak, with selective fading). There are 6; 24 Hz was
   +0.18 dB on Sum at 0.7 to 1 s, about 0 on Null, intervals across zero.
   Expect +0.1 to +0.2 dB Sum, 0 on Null. Also record the carrier readout
   against the known station frequency, because five bins at 24 Hz is
   120 Hz and SNR does not show a tracking error.
4. **Narrow digital modes, FSK/Digital: 8 captures** (PSK31, RTTY 45 baud,
   FT8 and FT4 on a busy band, Olivia). This is the highest risk: PSK31 is
   31 Hz wide, 1.3 bins at 24 Hz, and the occupancy split may miss it. The
   existing 26 cover wider signals. Expect 0 to +0.15 dB on Sum and a
   no-worse-than −0.25 dB result; a loss on PSK31 or RTTY would move
   FSK/Digital back to 12 Hz.
5. **Null against a real interferer: 4 captures.** Every Null figure so far
   is the depth on the wanted signal, because the set has no known
   interferer, and Findings 43's one local-interference capture is
   incoherent between the arms. Take a station and a second rig on the
   same band into both antennas (a low-power carrier or SSB tone), once
   with the interferer coherent between the arms. Expect Null 24 Hz
   +0.2 dB deeper than 12 Hz or more; this is the use Null exists for.
6. **Sample rates: one capture each at 96, 384 and 768 kHz** (Window, mid
   fade). Finding 42 says the block period and not the rate sets the result;
   expect within 0.1 dB of the same signal at 192 kHz at equal bin width. At
   768 kHz 24 Hz exists at 23.44 Hz and 12 Hz at 11.72 Hz, as expected, with
   no 6 Hz; it also tells the Pi 5 what a 32768-point block costs at 43 ms.

Offline, on the existing captures: the same sweep at 0.8, 0.9, 1.1, 1.2 and
1.5 s, to see whether 1 s is an edge or the middle of a slope.

### T-021, held-out: twelve captures taken after the policy was fixed

**Captures** (192 kHz, 60 s, 8192-point blocks, recorded 2026-10-08; the
capture notes were empty and the descriptions below are the operator's, the
labels inferred from their order and the filter): 3 SSB on 15 m near the
MUF with fading ("fairly typical for upper HF, not fast"; inter-arm ratio
correlation at 1 s of 0.82 to 0.93), 4 SSB on 20 m (0.90 to 0.97), 1 FSK on
20 m (mark and space about 1.5 kHz, filter 150 to 2550 Hz, correlation
1.00), 2 PSK31 (several signals at times in the 1.15 kHz filter), 1 multitone
mode, and 1 digital capture on about 14092 kHz. A 0.6 s stub is not used.
Run exactly as the others, with the engine's own Auto
(`run_ref --resolution auto`) as well as the fixed widths.

**Window, 7 SSB captures: the 24 Hz tier is confirmed.** Auto against
fixed 12 Hz, mean (95 % interval), worst capture:

| Averaging | Sum | worst | Null | worst |
|---|---|---|---|---|
| 0.2 s | +0.07 [−0.02, +0.16] | −0.11 | +0.74 [+0.40, +1.15] | +0.14 |
| 0.5 s | +0.04 [−0.03, +0.10] | −0.15 | +0.60 [+0.24, +1.07] | −0.05 |
| 1 s | +0.26 [+0.02, +0.58] | −0.12 | +1.07 [+0.21, +2.30] | +0.02 |

No capture is worse than −0.15 dB. One 15 m capture (`134008`, correlation
0.82) gains +1.18 dB on Sum and +4.5 dB on Null at 1 s. These are
single-recording, one-run-per-cell figures. The 15 m set is mid-fade,
not fast; the fast-fade question stays open.

**FSK on 20 m, one capture:** 24 Hz +0.18 / +0.14 / +0.07 dB on Sum at 0.2 /
0.5 / 1 s. A wide signal, as the old FSK/Digital set was.

**Narrow digital modes, 4 captures: 24 Hz fails, as feared.** Against 12 Hz
on Sum, the 24 Hz tier gave:

| Capture | 0.2 s | 0.5 s | 1 s | 3 s |
|---|---|---|---|---|
| PSK31 a | −2.74 | −3.09 | −3.03 | −3.53 |
| PSK31 b | −1.41 | −1.84 | −1.94 | −1.98 |
| multitone | −2.17 | −2.36 | −4.36 | −1.08 |
| 14092 digital | −1.78 | +1.53 | −0.02 | −0.29 |

A mean of −1.4 to −2.3 dB, with every PSK31 and multitone cell worse than
−1 dB, against the criterion of −0.25. The occupancy split needs the
resolution a 31 Hz signal does not have at 24 Hz. **FSK/Digital is taken out
of the 24 Hz tier** (policy now: Window and Carrier 24 Hz up to 1 s, 12 Hz
otherwise); the old 26-capture FSK/Digital set had missed it because its
signals are wide. At 6 Hz the same four are within ±0.5 dB of 12 Hz on
average (−0.05 / +0.50 / −0.20 / +0.56 / +0.11 dB from 0.2 to 6 s), and
carried by the 14092 capture, which gains +2.5 dB at 0.5 s and +2.3 dB from
3 s at 6 Hz (a narrow-tone mode, presumably FT8, whose tones are 6.25 Hz
apart). One capture is not a policy: finer bins for narrow-tone digital
modes are a candidate for more captures, not a change.

**Null.** Every Null figure is positive for 24 Hz on these captures too
(+0.6 to +2.5 dB, FSK and the digital capture the most), but they
are depth on the wanted signal and the captures have no separate
interferer, so they are not evidence for Null's actual job.

**What is closed.** Window at 24 Hz up to 1 s on mid-fade to slow-fade SSB
(item 1 of the list above, with 7 of the 10 asked for). The failure of 24 Hz
on narrow digital modes (item 4, with 4 of the 8), and its removal. The
engine reproduces the revised policy exactly on all 84 captures; over them
24 Hz on Window and Carrier gives Sum +0.06 / +0.05 / +0.02 / +0.02 / +0.05
dB and Null +0.23 / +0.17 / +0.22 dB at 0.2 / 0.3 / 0.5 / 0.7 / 1 s (Null at
0.2, 0.5 and 1 s), intervals above zero on Null and spanning zero on Sum,
lowest lower bound −0.03.

**What is still open.** Carrier (no new AM captures, six in the set), fast
fades, Null against a real interferer, 96, 384 and 768 kHz, and finer bins for
narrow-tone digital modes (FT8, Olivia, PSK at several signals).

## T-022: interferers - local noise on the MW band, an EMC source, and an AM station beside another

**Captures** (2026-10-08, 14:21 to 14:44; the capture notes were empty and
these are read from the recorded settings and the operator's description):

| Time | Signal | Recorded as |
|---|---|---|
| 142805, 142917 | local noise on the MW band, 698.6 kHz, USB, close AM broadcast | Null, 150 to 3050 Hz, Follow ticked (digital and window references) |
| 143059 | 693 kHz, SAM, wide filter | Sum, Carrier |
| 143304, 143345, 143402, 143436 | the same, EMC source nulled with a window offset (centre +6500 Hz, 3 kHz wide) | Null, FSK/Digital reference, Follow off; the slider moved through 0.2 to 6 s, and **crossing 1 s ends the capture** (143402 starts above it, nfft 16384) |
| 143613, 143739 | the same at 96 kHz and 768 kHz, 1.19 s | Null |
| 144115, 144142 | AM 6130 kHz with local interference on 6135 | Sum, Carrier |
| 144318 | AM 6130 kHz, the 6135 interferer nulled by a window | Null, window centre +6500 Hz, 3.3 kHz wide |
| 144446 | AM 6140 kHz, the 6135 interferer nulled | Null, window centre −5200 Hz, 3.3 kHz wide |
| 142118 | USB, 1.15 kHz filter, FSK/Digital | Sum (a digital capture, not a Null one) |

**The capture stopping at 1 s was Auto.** A capture file has one transform
size, and `diversity_auto_stop()` closes it, so Averaging crossing 1 s (24 Hz
on Window and Carrier, 12 Hz above) restarted the engine and ended the file.
(The same would have happened to a change of the old Resolution control.)
Fixed on the branch: while a capture is recording `diversity_auto_retarget()`
leaves the transform alone, and the menu's status tick catches up afterwards.
The files themselves are fine; they are what a crossing produces.

**Method.** Each capture through `run_ref` with the operator's own window and
Follow setting and objective (not forced as in T-019 to T-021), at 24, 12, 6
Hz and the engine's Auto, at 0.2, 0.5, 1, 1.2, 3 and 6 s (336 runs). Scored
(`sweeps/score_interf.py`) on the **second half of each capture**, where the
loop has settled: the depth in the operator's window (the interferer: the
output's power against arm 0 alone, in dB, more negative is deeper), the
change in the rest of the passband (the wanted signal), and, for the Sum
captures, the Sum SNR against the better antenna. **The first half is thrown
away because `run_ref` starts at w = 1 and the radio had already settled;**
on an interferer 25 dB hotter on one arm the cold start alone dominates the
power and made every cell read +3 to +9 dB until it was excluded.

**The replay reproduces the radio.** The weight the radio actually applied
(recorded in each block) and the engine's own settle to the same magnitude
and phase, and the depth over the second half agrees to 0.06 dB or better
on the six cleanest captures (698.6 kHz −5.52 against −5.52, 6130 kHz −9.65
against −9.65, 6140 kHz −8.58 against −8.58).

### Null depth on a stationary interferer does not depend on the bins or on Averaging

| Capture | depth, 12 Hz | 24 and 6 Hz and Auto minus 12 Hz, 0.2 to 6 s | wanted signal |
|---|---|---|---|
| 698.6 kHz local noise (digital ref) | −5.52 dB | within ±0.01 | 0.00 |
| 698.6 kHz local noise (window ref) | −5.01 | within ±0.01 | 0.00 |
| 693 kHz EMC, four captures | −1.56 to −3.44 | within ±0.01 | +0.5 to +0.6 |
| 693 kHz EMC at 96 kHz | −2.75 | within 0.01 | +0.46 |
| 693 kHz EMC at 768 kHz | −4.30 | within 0.01 | +0.47 |
| 6130 kHz AM, window on 6135 | −9.65 | within ±0.15 | +0.52 |
| 6140 kHz AM, window on 6135 | −8.58 | within ±0.05 | +1.53 |

For every one of these the loop converges to the same weight whatever the
bin width and averaging time, so **Auto costs nothing here and a fixed width
would have gained nothing**: no capture is more than 0.15 dB from the best.
The +0.2 dB that 24 Hz gave Null in T-021 is tracking of a moving wanted
signal, not interferer suppression. At 768 kHz a 6 Hz request is 11.72 Hz,
the same as 12 Hz, as T-021's table said, and nothing else changes at 96 or
768 kHz at 1.19 s: this closes the sample-rate item for this signal.

**The depth is the physics, not the bins.** On the MW captures arm 1 is 22 to
26 dB hotter in the window, and the best single complex weight (computed
directly from the data) is |w| = −27 dB and gives the same depth as the radio
did: −5.5, −5.0, −1.7 and −4.3 dB, not a deeper null that a better setting
would find. The noise is only partly correlated between the arms. The HF AM
captures null the 6135 interferer by −9 dB with |w| = 0.98, at +0.5 to
+1.5 dB on the wanted signal.

### Sum on the three Carrier captures

| Capture | 12 Hz vs better arm | 24 Hz, 6 Hz, Auto minus 12 Hz at 0.2 / 1.2 / 6 s |
|---|---|---|
| 693 kHz SAM, carrier | −3.6 dB | 24 Hz **+0.74 / +0.76 / +0.76**; 6 Hz −0.36 / −0.35 / −0.35; Auto +0.74 / 0 / 0 |
| 6130 kHz AM (a) | +1.3 / +1.1 / +0.9 | 24 Hz 0.00 / +0.04 / +0.04 |
| 6130 kHz AM (b) | +1.4 / +1.5 / +1.5 | 24 Hz −0.03 / −0.01 / −0.01 |

**This says Carrier wants 24 Hz at every averaging time, not only up to 1 s.**
It is also T-021's Carrier result (+0.36 to +0.38 dB at 3 to 6 s over six
captures, interval above zero): with these three, nine captures, a mean of
about +0.3 dB at 3 to 6 s, and none of the three new ones worse than
−0.03 dB. Auto stops
at 1 s on Carrier and gives that up (the 693 kHz capture would gain +0.76 dB
at 1.2 s and at 6 s). Candidate, not adopted: Carrier at 24 Hz at any
averaging time.

**Digital, the 142118 capture:** 24 Hz +0.14 / +0.37 / +1.26 dB and 6 Hz
+0.73 / −0.21 / −0.61 dB at 0.2 / 1.2 / 6 s, with no pattern; it keeps
FSK/Digital at 12 Hz, T-021's finding on narrow modes standing.

**Not covered.** The operator's perception: "nulls very well" is the audio,
and the depth above is the window power, which for the MW noise is −5 dB
against arm 0 alone. The wanted signal in the MW noise captures is not
separated from the noise by anything this measures.

## T-023: the 6145 kHz PV inverter noise - what a correlator can lock to

**Captures** (2026-10-12, 11:32 and 11:35, 60 s each, 192 kHz, centre 6145 kHz,
LSB 150 to 2850 Hz, both ADCs recorded; the notes were empty and these are
read from the recorded settings and the operator's description):

| Capture | Recorded as | Antenna on ADC1 |
|---|---|---|
| 113251 | Window, Sum, 8192-point blocks | the earlier antenna |
| 113509 | FSK/Digital, Sum, 16384-point blocks | **changed** before this capture |

The noise is inverter noise from a PV system. **The ADC1 antenna was changed
between the two captures**, so the two are not the same measurement of the same
path, and the differences below (level ratio, coherence, null ceiling) are the
antenna change, not the noise changing. `113509` is the case the operator
describes as nulling very well.

**Method.** The captures were read in full (11.5 million samples an arm) and
analysed with Welch spectra and cross-spectra, the power envelope, folding at
the burst rate, and a 256-point short-time transform (1.33 ms frames, 750 Hz
bins) for burst-gated covariances over 3 kHz passbands from -78 to +78 kHz.
Nothing here is a replay through `run_ref`: no engine code was run on these
captures yet. The analysis scripts were not kept (scratch work), so the figures
below are the record.

### The two arms

| | 113251 | 113509 |
|---|---|---|
| ADC1 above ADC2 | 8 to 10 dB | 15 to 17 dB |
| Whole-band coherence | 0.4 to 0.8 | 0.8 to 0.96 |
| Inter-arm weight, \|w\| | 2.0 to 2.4, phase 31 to 39 deg | 6.4 to 8.5, phase 65 to 86 deg |

The weight is a constant ratio plus a small delay (about 0.4 us, 20 to 25
degrees across 156 kHz): **one complex weight per passband holds, and it moves
slowly with the tuning.** Both captures are wideband across the whole 190 kHz;
the peak spacing along the spectrum measured 45 kHz in one and 54 kHz in the
other, so it is the burst's own spectrum and not a fixed feature to lock to.

### The noise is a 100.1 Hz burst train

- The power envelope is exactly harmonic: 100.1, 200.2, 300.3 Hz and up to at
  least 700 Hz, in both ADCs. The repetition rate was 100.10 Hz in `113509`
  and 100.12 Hz in `113251`, i.e. twice the grid frequency. Over the minute its
  timing wanders by about 0.2 to 0.3 ms (0.14 to 0.17 rad of the fundamental).
- In `113509` the bursts are about 2.2 ms wide (22 % of the cycle) and 16 to
  17 dB above the gaps, with a dip of about 6 dB inside each burst. The two
  ADCs' envelopes are the same (zero lag, correlation 0.90).
- In `113251` the wideband envelope of ADC1 shows only 1.8 dB of modulation
  because two strong stations (about -8 and +8 kHz) dominate its power. ADC2
  shows 0.91 depth, and the burst-dominated bins show 7 to 8 dB on/off in both
  ADCs, and 12 dB at the strongest band.
- **There is no spectral comb.** Searching for 100 Hz lines with the best
  offset per block, at 5.9 and 11.7 Hz bins, gave 0.2 to 0.6 dB line-to-valley
  in both captures, which is noise. Each burst has its own carrier phase; the
  structure is in the envelope. Our blocks are 43 to 85 ms and hold 4 to 8
  bursts, so a detector built on the bins of the block transform finds
  nothing: **the on/off gating has to be in the time domain, before the
  transform.**

### What to lock to: the burst-on minus burst-off covariance

The gate is derived from the bins outside the passband (here, burst-dominated
bins more than 6 kHz from it), so a wanted signal in the passband cannot
disturb it. In the passband the weight is

    w = -(Cab_on - Cab_off) / (Cbb_on - Cbb_off)

A stationary wanted signal contributes equally to both terms and cancels.

Tested by adding synthetic CW (20 wpm, random keying), SSB (syllabic),
AM (80 %) and 4-FSK (31 baud) to a clean 3 kHz band, arriving with an inter-arm
ratio different from the noise's. Weight error and the interferer suppression
that weight gives, `113509` at +18 kHz (the other two bands show the same):

| Wanted signal over the burst power | Plain least squares (as the engine now estimates) | On-frames only | On minus off |
|---|---|---|---|
| 0 dB | error 0.75, +2.4 dB | 0.44, +6.8 dB | **0.01, +17.4 dB** |
| +10 dB | 1.8, **-4.9 dB** (worse than none) | 1.5, -3.4 dB | **0.01 to 0.04, about +17 dB** |
| +20 dB | 2.1, -6.5 dB | 2.1, -6.3 dB | 0.07 to 0.29, +10 to +16 dB |

No mode behaved differently at 0 and +10 dB. The +20 dB cases that degrade
are keyed or syllabic signals, which correlate with the gate by chance over a
60 s average; a longer Averaging time should reduce that and this was not
tried. In the real captures the same difference estimator, next to the real
stations (-6 kHz in both, +13 kHz in `113509`), gave +4.1 dB against +0.4 dB
(`113251`) and +16.6 dB against +6.6 dB (`113509`) for the plain estimate.

### How deep it can null

The ceiling from the burst-gated coherence, 3 kHz passbands:

| | coherence | ceiling |
|---|---|---|
| 113509 | 0.96 to 1.00 | 12 to 27 dB; typically 15 to 19 dB |
| 113251 | 0.63 to 0.95 | 2 to 10 dB; typically 3 to 5 dB |

Both are the interferer's own power (burst-on minus burst-off), which is not
the same as the total passband power. `113251` is lower and its bursts are
lower in contrast; with the antenna change between the captures that is
expected to be the antenna, but this was not separated out. The band at +13 kHz
(a real station) is the exception in both: the burst contrast falls to 5 dB
and the off-burst coherence rises to 0.84 because the station is coherent
between the arms.

### What this implies for a correlator

1. A burst-timing tracker on 100.1 Hz and its harmonics, read from a wideband
   envelope **outside** the passband, following the grid drift. It needs no
   timer, so it does not conflict with settled decision 1.
2. A time-domain covariance accumulator gated by that tracker, with
   w = -dCab/dCbb applied on the engine's existing path. The cost is about
   one complex multiply per sample at the decimated passband rate.
3. A confidence measure: tracker lock (burst contrast) and the gated
   coherence, deciding whether the weight is applied, as the coherence gate
   does now. Hold the last weight when the interferer stops (decisions 2, 4).

**Not covered.** Two captures from one site, and one antenna change between
them. The wanted-signal test is synthetic; the real stations in the captures
are two. 48 and 96 kHz leave less spectrum outside the passband for the gate;
how much burst contrast survives there is not measured. The Null reference
code was not read, so how this fits it is not decided. No `run_ref` score yet.

## T-026: the empty-band stand-down, against today's engine

The stand-down (`fc0b3d1e`, `94b4cc6f`, on `feature/auto-diversity`) slews the
weight to zero, arm 0 alone, after both arms have carried nothing for 2 s
(`DIV_QUIET_DWELL`), and puts it back in one step when a signal returns. It
was the last "to port" item that conflicted with a settled decision. This
asks whether `TEST` still needs it.

**What it was for.** A held weight goes on adding the second antenna's noise
in dead air. The feature branch measured 12.18 dB of extra noise between
overs on `122843` and 3.5 dB over two thirds of a minute on `235906`, gains
on 7 of 19 wideband captures against one cost of 0.58 dB. That was before
LC-012 (the noise-floor gate) and before Level output.

**Measurement on `TEST`.** The 73 LSB, USB and CWL captures through today's
`run_ref` (Window reference, Sum, Level output as shipped). A stretch counts
as an empty band when both arms are within 3 dB of their own 5th-percentile
level, for more than 2 s, and only the blocks after that dwell are scored.
27 of the 73 have at least 10 such blocks (1.5 to 36 s). The figure is the
median output level over those blocks, against arm 0 alone (what the
stand-down would give) and against the better arm.

- Against arm 0: **within 0.2 dB on 15 of the 27, within 0.5 dB on 18**. Five
  differ by more than 1 dB: +1.8 dB (`000332`) and -1.4 to -3.1 dB (`000328`,
  `165548`, `122211`, `143433`). On those four the output is *below* arm 0, so
  a stand-down to arm 0 would be noisier there than the engine is.
- Against the better arm: 13 are at or below it, 7 are more than 3 dB above
  (+6 to +10 dB: `111328`, `162729`, `122119`, `122211`, `205923`, `150826`,
  `211946`). All seven are captures where arm 0 is the noisier arm, so the
  output is at arm 0's level, which is also where the stand-down would put
  it. Neither reaches the better arm.

**So** the 12 dB of the original finding is not there on `TEST` for Sum:
Level output holds the output at arm 0's level and the flat Sum weight shrinks
in dead air on its own (LC-012's scoring found -14 to -20 dB). What is left
for a stand-down to win is the one capture at +1.8 dB.

**What it would cost.**
- A timer, which settled decision 1 rules out and which this does not show
  failing the current rule.
- Its premise, "arm 0 is the antenna the operator would have been listening
  to", is false when arm 0 is the poor one. In the findings (Finding on the
  disconnected-converter capture, `diversity-measurements.md`) it pulled the
  output 26 to 35 dB below the live antenna for 10.4 s of 60 s.
- About 234 lines in `diversity_auto.c`, and a "quiet" state in the status line
  in `diversity_menu.c`.

**Decision (2026-10-14): not ported.** Added to the settled decisions as 5;
the stand-down is taken off the to-port lists. The "long gap" check in
`test_window` stays as a known gap (`GAP_STANDDOWN`) and keeps printing its
figures; its text now says so.

**Not covered.** Sum only: Best and Null were not scored. The empty-band test is
a proxy for the feature's own (`div_window_quiet()`, which uses the bounded
five-second minimum), not that function. No A/B with the feature built in; the
comparison is the output level against arm 0, which is what the stand-down
sets. The analysis script was not kept.


## T-027: RADE V2 on 40 m, mid-morning, weak stations under SSB interference - the V2 reference on air

**Captures.** Five of 60 s each, 2026-10-29, `captures/divcap-20261029-112951`, `-113200`, `-113322`,
`-113613`, `-113838`. All at 7.177 MHz DIGU, 192 kHz, 16384-point blocks (85 ms), 703 blocks each, RX filter
1000-2000 Hz, **RADE V2 reference (5), Sum, Averaging 1.07 s**, no context change, no dropped block, no arm
swap (arm 0 is ADC1). ADC1 has 10 dB of attenuation and ADC2 none, in every block. They are the first captures
taken on the V2 reference, and the first V2 captures with the RADE engine's own log beside them
(`rade-logs/20261029-112930`, started 11:29:30 UTC; the captures start at 20, 149, 231, 402 and 547 s into it).

Operator's description: mid-morning on 40 m, RADE V2 stations that are not strong, at times under severe SSB
interference. Stations the log decoded: DJ3KJ, DK3UD, DK7XU.

**What the log says the five were.**

| Capture | Log time | In sync (live) | Mean SNR in sync | What was on |
|---|---|---|---|---|
| `112951` | 20-80 s | 93.4 % | +2.4 dB | DJ3KJ to 41 s, then an over with no call decoded |
| `113200` | 149-209 s | 92.6 % | +0.4 dB | DJ3KJ then an over with no call decoded |
| `113322` | 231-291 s | 91.5 % | +0.1 dB | DK3UD, then short overs |
| `113613` | 402-462 s | 81.8 % | -2.9 dB | DK3UD to 445 s, then DJ3KJ (capture second 43 on) |
| `113838` | 547-607 s | 44.1 % | -5.7 dB | five short overs, 2 to 9 s each, DK3UD at 569 s (-9 dB) |

The set runs from comfortable to marginal, and gets worse with time. Out-of-band energy (1.9 to 2.8 kHz above
the dial, outside the V2 carriers) sits, against each arm's own quiet floor (300 to 1000 Hz), 5 to 12 dB above
it in `112951` and `113200`, 1 to 7 dB in `113322`, 12 to 22 dB in `113613` and 8 to 21 dB in `113838`, on both
arms alike. The operator calls it SSB; it was not demodulated here.

### Method

Each capture decoded by rade_c's V2 receiver (`score_radev2`, pin `cc17222`), several streams side by side:
each arm alone, `radio` (arm 0 + w arm 1 with the weight the radio recorded as applied, i.e. what the operator
heard), the Window and FSK/Digital references replayed through `run_ref` with the settings `TEST` uses, and
weight series from `cp_replay` (the V2 tracker run cold over the capture). The score is the paired comparison
over the 1 s bins where either arm shows a V2 signal (25 to 55 bins): decoded |aux| leads, as in
`docs/tools/radev2-scoring.md` on `test/radeV2-correlator`.

**The offline `radio` stream is what was heard.** Decoded offline, its sync is 92.7, 87.8, 90.3, 77.0 and
43.4 % (including the receiver's 1.5 s hangover) against 93.4, 92.6, 91.5, 81.8 and 44.1 % in sync in the
live log; its SNR in sync is +2.4, +0.3, 0.0, -2.7 and -5.8 dB against +2.4, +0.4, +0.1, -2.9 and -5.7 dB in
the log. Both decoders agree to 0.1 to 0.2 dB, so the other streams, which only differ in the weight, can be
read as what the radio would have heard.

### Result 1: the V2 reference against the antennas and the other references

Mean decoded |aux| over the bins (1.0 is a certain decode; arms 0 and 1 alone; `select` is the better arm bin by
bin, with hindsight):

| Capture | Bins | Arm 0 | Arm 1 | Select | **Radio (V2, unit weight)** | Window | FSK/Digital |
|---|---|---|---|---|---|---|---|
| `112951` | 55 | 0.884 | 0.859 | 0.912 | **0.923** | 0.923 | 0.883 |
| `113200` | 47 | 0.824 | 0.819 | 0.877 | **0.903** | 0.906 | 0.861 |
| `113322` | 50 | 0.750 | 0.880 | 0.900 | **0.878** | 0.872 | 0.726 |
| `113613` | 41 | 0.487 | 0.756 | 0.792 | **0.745** | 0.761 | 0.713 |
| `113838` | 25 | 0.251 | 0.760 | 0.761 | **0.637** | 0.592 | 0.468 |

- **Strong half (`112951`, `113200`): the combiner beats both antennas** (+0.04 and +0.08 over the better arm),
  and sits on the per-bin selection bound or above it. Window gets the same.
- **`113322` and `113613`: it matches the better arm (-0.002, -0.011) and is below selection.** Window
  matches it (+0.006, -0.016).
- **`113838`, the marginal capture, is where it falls apart: -0.123 against arm 1 alone.** Sync time is
  43 % against 61 % for arm 1, and 14 % for arm 0. Combining the two arms *at equal gain* was worse than
  listening to one of them.
- **Where the references part company is the SSB, a little:** on `113838` the V2 prefix weight is ahead of
  Window by +0.045 |aux| (sync 43 % against 41 %) and of FSK/Digital by +0.17. On the other four it is within
  0.016 of Window. With 25 bins on one capture the 0.045 is the direction the design predicted, not a size.
  (An earlier version of this entry had Window at 0.449 and the lead at +0.19. That was a fault in how the
  replayed weights were read, see Not covered.)
- FSK/Digital is worse than the V2 reference on every capture and below the better arm on four of five.

### Result 2: the loss on the weak captures is the weight's gain, not its phase

The V2 reference issues a unit co-phase weight on purpose (`diversity-radeV2-cp.md` section 4.3). Arm 0 (ADC1,
10 dB attenuated) has a floor 6.8 dB *higher* than arm 1's in the quiet part of the band in every block of every
capture, so the two arms are not at equal noise, and in three of the five (`113322`, `113613`, `113838`) arm 1
is the better antenna by a wide margin for the stations heard. Adding the poor arm at full gain adds its noise
and its share of the SSB.

The tracker's logged maximal-ratio weight (`mrc_re`/`mrc_im`: the same phase, gain from each arm's prefix noise,
capped at 4) was run through the same decoder, with the engine's slew (15 % of the way per block), cold over the
capture (lock rule 0.25, 3 of 4, tolerance 25, so that every capture locks, 4 to 8 s):

| Capture | Radio (unit, live) | V2 unit weight, replayed | **V2 noise-weighted** | Gain over radio | Against the better arm |
|---|---|---|---|---|---|
| `112951` | 0.923 | 0.921 | **0.927** | +0.004 | +0.043 |
| `113200` | 0.903 | 0.897 | **0.912** | +0.009 | +0.088 |
| `113322` | 0.878 | 0.874 | **0.902** | +0.024 | +0.022 |
| `113613` | 0.745 | 0.743 | **0.783** | +0.038 | +0.027 |
| `113838` | 0.637 | 0.647 | **0.750** | +0.113 | -0.010 |

Sync time on `113838`: 54 % against 43-45 % for the unit weight and 61 % for arm 1. The replayed unit weight
reproduces the live radio to within 0.01 on all five, so the replay is a fair stand-in.
The noise-weighted weight is at or above the unit weight on **all five, with the gain growing as the capture
gets harder**, and it is at or above the better arm except by 0.010 on `113838`, and within 0.011 of the per-bin selection bound
everywhere.
The tracker's own prediction from section 9.3 pointed the same way: its prefix-SNR for maximal ratio over equal
gain was +0.4 to +1.0 dB on the four captures where it was locked for most of the minute.

What the numbers are worth: a few hundredths of |aux| on the first four captures is below what a listener hears
on this band; the one that matters is `113838`, where the gain is about ten points of sync time, some six
seconds of a minute of receivable speech.

### Result 3: letting the weight update when the prefix is weaker does not help

In 35 % of the blocks where the decoder was in sync on `113838` (live log; contrast from the cold replay) the prefix contrast was below the 0.20 hold threshold, so
the weight was frozen while the signal was decodable (the engine was holding in 67 % of blocks). Lowering the
threshold in a scratch build of the module (0.10, and 0) with the same noise-weighted weight and slew made the
decode *worse*: 0.750 became 0.654 and 0.665 on `113838`, and the other four moved by 0.012 or less. A weight made from a prefix this weak is worse than the one held. The gate is doing its job here.

### Result 4: what the live engine did

- Locked in all 703 blocks of the last four captures (it carried the lock from the one before; `112951` locked
  at block 95). Applied weight within 2.5 to 5.2 degrees (median) of the module's own target on the first four,
  11 degrees on `113838` (90th percentile 37).
- **Held** (prefix below threshold) 30, 25, 31, 42 and 67 % of blocks; mostly single blocks, but on `113838`
  runs up to 4.2 s. The slew stops when the hold begins, so the applied weight is left part of the way there:
  its magnitude was below 0.9 for 3 % of blocks on `112951` and 44 % on `113838`, below 0.7 for 22 % there.
  Replayed with no slew, holding each new weight as it comes (loose lock, as in result 2), the noise-weighted
  weight scores 0.921, 0.909, 0.905, 0.808 and 0.657 against 0.927, 0.912, 0.902, 0.783 and 0.750 slewed, and
  the unit weight 0.922, 0.891, 0.874, 0.771 and 0.569 against 0.921, 0.897, 0.874, 0.743 and 0.647. So the
  slew helps the weakest capture by about 0.08 to 0.09, costs `113613` about 0.03 and does nothing on the
  others; the rate was then swept (`diversity-radeV2-cp.md` section 12.10). The stopped slew at a hold is a smaller matter, not sized.
- **Cold acquisition under the SSB** (the shipped rule, 0.30, 4 of 5, tolerance 20): the module locks at 8, 6
  and 5 s on `112951`, `113200` and `113322`, **at 47 s on `113613`**, and at 9 s on `113838`. With the loosest
  rule from section 5.4 it locks at 4 s on `113613`. In use the lock carried across overs, so the exposure is
  the first lock after a retune, not each over. The loose rule's cost, locks on AM broadcast, is in section 5.4.
- **Station against antenna.** On `113613` the changeover from DK3UD to DJ3KJ at second 43 swaps the better
  arm: arm 1 decodes 100 % of seconds 3-38 against arm 0's 0-76 %, then arm 0 decodes 100 % of seconds 44-59.
  A fixed antenna choice is wrong for one of the two; the combiner has to follow the change, and the
  noise-weighted weight does it without a decision.

### Not covered

- Five captures in one session, three stations, one band, one morning. The ordering is the same on all five;
  the size is from the last one.
- The weight series are cold replays of the module, not the engine; the live weight agrees with them
  within degrees, but the live engine's lock carried from the capture before.
- The noise-weighted weight was chosen for testing *because* the tracker logged it; no other gain rule was tried.
- The SSB was not separated from the V2 band, only seen next to it. Its effect is inferred from where the
  decodes fail.
- |aux| flattens near its ceiling: the strong captures cannot separate streams that differ by under 0.02.
- Which antennas are on ADC1 and ADC2, and why ADC1 had 10 dB of attenuation, is not recorded here.
- The analysis scripts were not kept. The `score_radev2` binary predates capture format 5 and reads
  version 4, so it was run on copies with the version field patched; the engine fields it does not use were
  not read. The tool's source lives on `test/radeV2-correlator`.
- **A trap in scoring a `run_ref` weight file with `score_radev2`.** The reader takes the file's `ok` column as
  "a new weight this block" and, where it is 0, ignores that row's `wr`/`wi` and repeats its own previous value,
  starting from 0 (arm 0 alone). The `run_ref` file already holds the weight in force on every row, so the
  `ok` column is to be set to 1 before scoring. Scored with `ok` as written, Window on `113838` read 0.449 and
  the engine path's noise-weighted weight 0.616, against 0.592 and 0.754 corrected; on the other four, Window moved
  by 0.01 or less, and the engine path's weight by 0.006, 0.014, 0.031 and (`113613`, unlocked for 47 s, so arm 0 alone
  on this reading) 0.29. Caught on 2026-10-29 when the engine
  path (`run_ref --ref rade2`) did not reproduce a replay it matched weight for weight. Every figure in this entry
  is with `ok` = 1 (the recorded `radio` stream does not use a file).

## T-028: the noise-weighted gain on air (60 m), and the Averaging time over seven V2 captures

**Captures.** Three, 2026-10-29, `captures/divcap-20261029-152724` (3.632 MHz, 80 m), `-155202` and `-155434`
(5.354 MHz, 60 m). DIGU, 192 kHz, 16384-point blocks, 703 blocks each, RX filter 1000-2000 Hz, RADE V2
reference, Sum, **Averaging 1.07 s**, no attenuation on either ADC, no arm swap, no context change. The binary was
built with the noise-weighted gain (`5a23387b`), so these are the first captures where the **applied weight is the
noise-weighted one**: the live weight's magnitude has a median of 0.50 (10th to 90th percentile 0.28 to 0.74), where
it was 1.0 before. RADE log: `rade-logs/20261029-152708` (started 15:27:08 UTC; the captures start at 16, 1494 and
1646 s into it). ADC1 is the inverted L and ADC2 the active loop.

Stations (log): on 60 m DK8EQ and DL2GRF in turn, overs of 12 to 36 s, mean SNR -0.9 to +2.4 dB, every over closed
by an end-of-over frame. On 80 m a signal at about -7 dB in overs of 2 to 8 s (no call decoded).

### Result 1: 60 m, the live noise-weighted weight

Decoded |aux| over the bins with a V2 signal (50 and 49 bins; `ok` = 1 for the replayed weights, see the trap at the end
of T-027). `Radio` is the live engine's noise-weighted weight; `Unit (replay)` is what the unit weight of the old
code would have given on the same capture, replayed:

| Capture | Arm 0 | Arm 1 | Select | **Radio (live, noise-weighted)** | Window | FSK/Digital | Unit (replay) | Noise-weighted (replay) |
|---|---|---|---|---|---|---|---|---|
| `155202` | 0.875 | 0.541 | 0.881 | **0.889** | 0.889 | 0.887 | 0.872 | 0.885 |
| `155434` | 0.906 | 0.638 | 0.912 | **0.917** | 0.916 | 0.913 | 0.895 | 0.913 |

Sync time: arm 0 86.7 and 82.2 %, arm 1 52.2 and 63.7 %, radio 85.7 and 82.2 %. The offline decode of the radio's
own stream agrees with the live log (in-sync time from the log 86.7 and 82.2 %; SNR in sync -0.2 and -0.1 dB against
log overs of -0.9 to +2.4 dB).

- **The direction is the other way round from T-027, and the same weight handles it.** On 40 m arm 1 (the loop) was
  the better antenna for the weak stations; here arm 0 (the inverted L) is, by 3.0 and 3.8 dB of prefix SNR
  (median) with equal band power, and arm 1 decodes only 52 and 64 % of the time. The weight turned arm 1 down
  (gain 0.5 against 1.0) with nothing switched.
- **The unit weight would have lost to the better arm here**: 0.872 and 0.895 against arm 0's 0.875 and 0.906
  (-0.003, -0.011). The live weight is above it (+0.014, +0.011), **+0.017 and +0.022 over the unit weight**. This
  is the mechanism T-027 found (equal gain adds the poorer arm's noise), seen on the other pair of antennas, and
  predicted by the tracker's prefix SNRs: maximal ratio 3.2 and 3.1 dB against equal gain 2.6 and 2.5.
- **Its size is small, and it should be read that way.** Sync time is the better arm's to within a point
  (85.7 against 86.7 %, 82.2 against 82.2 %), and Window and FSK/Digital are level with it (within 0.004 and
  0.002). On a clean signal at about 0 dB RADE SNR with one good antenna the combiner's worth is not being worse
  than that antenna, which the old weight was.
- **The offline replay of the noise-weighted weight tracks the live one** (0.885 and 0.913 against 0.889 and
  0.917), so the replays in this entry stand in for the live weight.
- **The level.** The decoder's AGC gain in sync is 0.77 and 0.79 (median; 10th to 90th percentile 0.69 to 0.93), against
  0.79 to 0.80 (0.74 to 0.85) in T-027 with the unit weight. The output of the noise-weighted weight is 2 to 3 dB
  louder (T-027, section 12.4 of the V2 note), and the decoder's gain did not move: the AGC absorbs it, as assumed.

### Result 2: the 80 m capture, which is not a test of the weight

`152724` never locked under the shipped rule (0 of 703 blocks), so the weight stayed at its starting 1 + 0j, equal
gain. Arm 1 decodes nothing at all there (0 % sync) and arm 0 33 % (-4.2 dB), so equal gain sums a dead arm into the
good one: radio 26 % sync and |aux| 0.677 against arm 0's 33 % and 0.690, over seven bins. The loose lock rule of
T-027 locks at 38 s. Two things to keep: the weak, short overs of an 80 m signal at -7 dB are beyond the shipped
lock rule (candidate 3), and until the tracker locks the weight is plain equal gain.

### Result 3: the Averaging time

The question left open: what Averaging does to the weight. The noise-weighted weight with the engine's slew
(15 % per block) was replayed from every V2 capture of today (seven, `152724` excluded) at the Averaging values from
the menu's range, loose lock rule, `ok` = 1. Mean decoded |aux|:

| Averaging | `112951` | `113200` | `113322` | `113613` | `113838` | `155202` | `155434` | Mean |
|---|---|---|---|---|---|---|---|---|
| 0.2 s | 0.931 | 0.910 | 0.899 | 0.768 | 0.638 | 0.901 | 0.918 | 0.852 |
| 0.4 s | 0.928 | 0.916 | 0.902 | 0.780 | 0.636 | 0.891 | 0.913 | 0.852 |
| 0.8 s | 0.926 | 0.911 | 0.904 | 0.790 | 0.743 | 0.888 | 0.921 | 0.869 |
| **1.07 s** | 0.927 | 0.912 | 0.902 | 0.783 | 0.750 | 0.885 | 0.913 | 0.867 |
| 2 s | 0.928 | 0.907 | 0.903 | 0.790 | 0.747 | 0.882 | 0.915 | 0.867 |
| 4 s | 0.917 | 0.904 | 0.901 | 0.780 | 0.785 | 0.887 | 0.918 | 0.870 |
| 6 s | 0.918 | 0.904 | 0.904 | 0.782 | 0.813 | 0.880 | 0.912 | 0.873 |

Sync time of the weakest capture, `113838`: 46.8, 46.9, 53.9, 54.2, 54.2, 58.8 and 59.0 %; the other six move by
at most 4 points across the whole range. Frame-sync confidence says the same (mean 0.813, 0.811, then 0.824 to 0.827).

- **On six of the seven it does not matter**: the spread across 0.2 to 6 s is 0.012 to 0.022 on each (|aux| is near
  its ceiling there, so differences under 0.02 are not resolved), with no consistent direction. The strongest, `155202`
  and `112951`, are slightly better short (0.901 at 0.2 s against 0.880 at 6 s; 0.931 against 0.918).
- **On the weak one it matters a lot, and in one direction**: under 0.8 s the weight falls to 0.64 (a noisy phase and
  a noisy gain are followed), 0.74 to 0.75 at 0.8 to 2 s, then 0.785 at 4 s and 0.813 at 6 s, the end of the menu.
  Going from 1.07 s to 6 s gains 0.063 there and costs 0.001 to 0.021 elsewhere.
- **Where that leaves the default**: 1.07 s is within 0.006 of the best mean, and the whole band from 0.8 s up is flat on
  the mean (0.867 to 0.873). Nothing here argues against it. What the sweep adds is that *below* 0.8 s a weak signal
  loses badly, and that a longer time is the safer way to err for weak signals, at a cost of at most 0.02 on strong
  ones.
- **What it rests on**: one weak capture drives the whole dependence. Whether the benefit of 4 to 6 s holds for other
  weak signals, or only for that one's SSB and fading, is not known. A setting that depends on the signal would be a new
  mechanism for an effect seen on one capture in seven (settled decision 3); not proposed.

### Not covered

- Two 60 m captures, two stations in one session; the clean-signal comparison cannot separate the weights by more than
  0.02.
- No live A/B: Window and FSK/Digital are replayed offline, not run in the same minute; the live run was on the V2
  reference throughout.
- The sweep varies the Averaging time of the weight only. The detection profile (0.5 s) and the slew (15 % per block)
  stay fixed; the lock rule is the loose one, so that every capture locks.
- The Averaging figures are replays of the module on recorded blocks, not the engine; the engine path matched the replay
  to a degree or so on the captures of T-027.
- The `cp_replay` self-check against the engine's recorded state is clean on the two 60 m captures (1 of 703 blocks) and
  not on `152724` (667 of 703, the engine never locked there); see the V2 note, section 12.11.

## T-029: 80 m, marginal V2 signals on both arms, and what the engine does between a reset and a lock

**Captures.** Two on 80 m, `captures/divcap-20261029-210251` and `-210414` (3.790 MHz DIGU, 192 kHz, 16384-point blocks, RADE V2
reference, Sum, 1000-2000 Hz), and one more 60 m capture from earlier that day, `-161102` (5.354 MHz), which nobody had analysed:
it is included. All with the noise-weighted gain live. RADE log: `rade-logs/20261029-152708` (still running; the captures start at
2634, 20143 and 20226 s into it). ADC1 inverted L, ADC2 active loop.

| Capture | Averaging | ADC1 attenuator | Context | Log (in the capture's minute) |
|---|---|---|---|---|
| `161102` | 0.65 s | 0 dB | locked throughout | DC0ZO then DL2GRF (-2.8 dB); in sync 78 %, mean SNR +0.0 dB |
| `210251` | 0.93 s, 1.22 s from 44 s | 0, stepped to 12 then 10 dB at 19 to 23 s | **14 engine resets** at the steps | SV8TMV, one long over, in sync 99 %, mean -1.9 dB |
| `210414` | 1.22 s | 10 dB | locked throughout | short overs of 2 to 13 s at -4.6 to -7.7 dB (one at +1.7), in sync 67 %, mean -4.6 dB |

The operator changed the Averaging time and the ADC1 attenuator during these, which is why the three differ in both.

### Result 1: the full minute, as scored

Decoded |aux| over the bins with a V2 signal on either arm (43, 53 and 18 bins; `ok` = 1). Radio is the live engine; `Unit` and
`Noise-w.` are cold replays of the module (loose lock rule, the recorded Averaging, the engine's slew):

| Capture | Arm 0 | Arm 1 | Select | **Radio (live)** | Window | FSK/Digital | Unit (replay) | Noise-w. (replay) |
|---|---|---|---|---|---|---|---|---|
| `161102` | 0.888 | 0.561 | 0.888 | **0.897** | 0.890 | 0.881 | 0.896 | 0.894 |
| `210251` | 0.824 | 0.795 | 0.868 | **0.880** | 0.850 | 0.828 | 0.731 | 0.748 |
| `210414` | 0.786 | 0.291 | 0.810 | **0.825** | 0.712 | 0.771 | 0.620 | 0.636 |

- **The live weight is above the better arm on all three** (+0.009, +0.056, +0.039), and above per-bin selection on the 80 m pair
  (+0.012, +0.015). On `210251` the two arms are about as good as each other (0.824, 0.795), the case combining is for.
- **Window is below the better arm on `210414`, by 0.074, and 0.113 below the V2 weight**: the marginal-signal case the prefix gate
  is meant for, and the largest gap to Window yet (T-027 had +0.045, on one capture). On `210251` it is 0.030 behind the radio,
  on `161102` level.
- **The replay columns on the 80 m pair are not a test of the weight and must not be read as one.** They score *below* both arms
  (0.731, 0.620). See result 2: the replay is unlocked, at weight 1 + 0j, for the first part of each minute, and the live engine was not.
- Radio against the log: the offline decode agrees on SNR in sync (+0.14, -1.87, -4.78 dB against +0.03, -1.88, -4.59 dB in the log)
  and on sync time for `161102` and `210251` (74.7 and 97.2 % against 78 and 99 %). **On `210414` it does not: 52 % against 67 %**
  on a signal at -4.6 dB, where rade_c's standalone receiver and the radio's decoder can differ on whether a weak over is held. The
  comparisons in this entry are all between streams read the same way, which is the part that holds.

### Result 2: the same minute cut at the lock

The replays (and a cold engine) start with the weight 1 + 0j and no lock; the live engine had a weight and, on `210251`, lost
its lock at the attenuator steps. Cut by when the module was locked in the replay:

| `210251` | Bins | Arm 0 | Arm 1 | **Radio** | Window | Unit (replay) | Noise-w. (replay) |
|---|---|---|---|---|---|---|---|
| 0-12 s, before the first lock | 12 | 0.817 | 0.902 | **0.930** | 0.896 | **0.581** | **0.581** |
| 12-30 s, attenuator steps, resets | 18 | 0.872 | 0.847 | **0.914** | 0.888 | 0.727 | 0.745 |
| 30-60 s, locked | 23 | 0.790 | 0.699 | **0.828** | 0.796 | 0.812 | **0.837** |

| `210414` | Bins | Arm 0 | Arm 1 | **Radio** | Window | Unit (replay) | Noise-w. (replay) |
|---|---|---|---|---|---|---|---|
| 0-12 s, before the replay's lock | 5 | 0.853 | 0.909 | **0.935** | 0.888 | 0.367 | 0.365 |
| 12-60 s, locked | 13 | 0.760 | 0.053 | **0.782** | 0.645 | 0.718 | 0.741 |

- **Where all streams are locked, the picture is T-027's**: noise-weighted above unit (+0.025 and +0.023), and above the better arm
  (+0.047, -0.019 for the replay on `210414` against +0.022 for the live radio on 13 bins), and Window behind on the marginal one.
  The live radio and the replay differ by 0.04 on `210414` with weights within a few degrees of each other: that is the noise
  in the score at 13 bins, and it limits what these windows can say.
- **Before the lock the weight in force is worth a great deal, and 1 + 0j is the worst case here.** The replays at 1 + 0j score
  0.581 and 0.365, far below either arm, because on this installation the two arms sit about 150 to 160 degrees apart in phase and
  equal gain nearly cancels the signal. The live engine, holding the weight it had (`210251`: |w| 3.84, -161 degrees for the first 12 s),
  scored 0.930, above both arms. **When the tracker locked at 11.9 s its first weight was 4.00 at -165 degrees**: the held weight
  was within 4 degrees of the right one.
- That is one capture, and the inter-arm phase of an inverted L and a loop need not stay put: it sits near -145 to -175 degrees in
  `161102`, the start of `210251` and the start of `210414`, and near -42 and +137 degrees later in `210251` and `210414`. It
  supports holding the weight across a retune or an attenuator step rather than resetting it (settled decision 2), and
  it says what the plain 1 + 0j start costs when the arms are in antiphase: up to 0.3 in |aux| for as long as the lock takes.
  (The `80 m` capture of T-028 is the same case without any lock: the weight stayed 1 + 0j.)

### Result 3: attenuator steps and the lock

On `210251` the operator stepped the ADC1 attenuator 0 to 12 dB and back to 10 dB over 4 s (14 context changes). Each one resets the
engine's statistics (`div_context_changed()`), so the module unlocked at 19.1 s and **locked again at about 30 s**, 7 s after the last
step; the weight was held meanwhile (hold 83 % of blocks 210 to 280) and its magnitude fell from 3.95 to 1.25, a factor 3.2: the
10 dB of the net step, so the held weight was rescaled with the attenuation, as it should be. During that stretch the decode held
up (|aux| 0.914 for 12 to 30 s against the arms' 0.872 and 0.847) because the held weight was right.

### Result 4: gain cap and the loop

`161102` and the start of `210251` run at |w| 3.1 to 4.0, the cap (4) most of the time: the loop hears an absolute level 10 or so dB
below the inverted L (noise as well as signal), so maximal ratio asks for a large gain on it even where it is the poorer arm
(`161102`: arm 1 decodes 0.561 against 0.888). Unit and noise-weighted replays are level there (0.896, 0.894), so the cap binds without
cost on that capture; T-028's sweep had found cap 4 to 10 flat.

### Not covered

- Three captures, one evening, one station for the 80 m long over; the lock-state windows have 5 to 23 bins and a score noise of a few
  hundredths. No new Averaging sweep: the operator changed it between and inside the captures, and the unlocked starts confound a replay.
- The live engine's stale weight at the start of `210251` is one example of its being right. Whether it is right in general is not measured.
- Which stations transmitted what, and how far, is not recorded here.

## T-030: the weight before the prefix has locked

**Question** (T-029): what should the combiner apply while the V2 tracker has no weight to give? Today it applies whatever is in force:
the weight from the last time round (kept across a retune, rescaled for an attenuator step, saved in the props), and `1 + 0j` (equal gain) on
a fresh start (`radio.c`, LC-037). The tracker issues a weight only when locked and the prefix is present. Two things from the operator
bound the answer: **RX1 will usually already be the better arm**, but **the SNR measurements, when they arrive, are not to be ignored**.
This is the offline measurement; nothing is built.

**Method.** The ten usable V2 captures of 2026-10-29 (five 40 m, three 60 m, two 80 m), replayed from cold, scored on decoded |aux| over
the bins in the **first 15 s** that have a V2 signal on either arm (120 bins in all). After the first weight every scheme is the same
noise-weighted weight with the engine's slew, so the schemes differ only in what is applied before it. The weights are forward-filled with
`ok` = 1 (see T-027). Replay lock rule: the loosest of section 5.4 (0.25, 3 of 4, tolerance 25) except where noted.

| Scheme | What is applied until the first weight | Pooled \|aux\|, 15 s | Captures below arm 0 by more than 0.05 |
|---|---|---|---|
| arm 0 alone | the operator's RX1 | 0.754 | 0 |
| arm 1 alone | | 0.843 | 3 |
| **equal gain, 1 + 0j (today on a fresh start)** | `w = 1` | **0.815** | **2** (`210251` 0.595, `210414` 0.365) |
| arm 0 only until the lock | `w = 0` | 0.816 | 0 |
| **Window until the lock** | the Window reference's own weight (`run_ref --ref band`) | **0.875** | **0** |
| provisional weights from the first sign of the prefix | the tracker's weight from a lock rule of 1 of 1 (first weight 1 to 6 s, against 4 to 12 s) | 0.875 (from 1 + 0j), 0.863 (from 0) | 1, 0 |
| provisional arm choice from the prefix SNRs | arm 0 until the SNRs say arm 1; then arm 1 dominant in phase | 0.867 | 0 |
| ceiling: the weight the tracker finds at its lock, applied from the start | | 0.903 | 0 |

Per capture (|aux|, first 15 s):

| Capture | Bins | Arm 0 | Arm 1 | 1 + 0j | w = 0 | Window until lock | Provisional (from 1 + 0j) | Ceiling |
|---|---|---|---|---|---|---|---|---|
| `112951` | 14 | 0.907 | 0.900 | 0.929 | 0.904 | 0.926 | 0.935 | 0.917 |
| `113200` | 15 | 0.865 | 0.777 | 0.922 | 0.879 | 0.934 | 0.923 | 0.931 |
| `113322` | 13 | 0.579 | 0.901 | 0.891 | 0.832 | 0.893 | 0.905 | 0.910 |
| `113613` | 11 | 0.276 | 0.727 | 0.592 | 0.510 | 0.564 | 0.597 | 0.737 |
| `113838` | 9 | 0.315 | 0.821 | 0.757 | 0.389 | 0.757 | 0.799 | 0.837 |
| `155202` | 9 | 0.890 | 0.832 | 0.921 | 0.907 | 0.926 | 0.921 | 0.928 |
| `155434` | 14 | 0.892 | 0.850 | 0.914 | 0.909 | 0.918 | 0.919 | 0.930 |
| `161102` | 15 | 0.944 | 0.816 | 0.947 | 0.941 | 0.947 | 0.952 | 0.937 |
| `210251` | 15 | 0.836 | 0.906 | 0.595 | 0.843 | 0.904 | 0.902 | 0.938 |
| `210414` | 5 | 0.853 | 0.909 | 0.365 | 0.894 | 0.899 | 0.719 | 0.921 |

### What it says

- **The start weight is worth up to 0.09 pooled (0.903 against 0.815), and a lot more in single captures** (0.3 to 0.5 where the arms
  are in antiphase). The two failures of equal gain are exactly the two 80 m captures, where the arms are about 150 degrees apart.
  Equal gain costs nothing, or helps, wherever the arms happen to be near in phase (the 40 m and 60 m captures).
- **Starting from arm 0 alone is safe and gains nothing.** Pooled it ties equal gain (0.816 against 0.815) and never goes below arm 0 (by
  construction), but it loses badly where arm 1 is the better antenna: `113613` 0.510 against 0.727, `113838` 0.389 against 0.821.
  **RX1 is the better arm in seven of these ten captures over the minute, in five over the first 15 s, and clearly the worse in three**
  (`113322`, `113613`, `113838`), so a prior that RX1 is better is right most of the time and wrong enough of the time to matter. That is the case for letting the measurements in.
- **Window until the lock does best of the schemes that need no new detection, and fails nowhere**: 0.875 pooled, two thirds of the way
  from equal gain to the ceiling, no capture below arm 0 by more than 0.05, and no false-lock exposure, because it needs no V2 lock at all.
  Its weakness is the one Window has: on `113613` (strong SSB) it follows the SSB (0.564 against arm 1's 0.727 and the ceiling's 0.737),
  no better than equal gain.
- **Provisional weights from the first sign of the prefix reach the same 0.875, and cannot be used as they stand.** Made from a lock rule
  of 1 of 1, the tracker issues weights on **67 of 147 captures that are not V2** (25 of them on more than a tenth of their blocks):
  LSB 13 of 19, USB 16 of 33, digital-lower 21 of 36, SAM 9 of 15, CW-lower 4 of 23, AM 2 of 11, digital-upper 2 of 10. The shipped rule
  does it on 2 (the AM broadcast of section 5.4), the loosest one on 9. A rule that lets weights through on CW, SSB and a tune carrier is
  the one the operator ruled out. Its arm-0-prior variant (0.863) and its prefix-SNR arm choice (0.867) are no better than Window.
- **The SNR measurements do help once there is a weight to make, and that is the lock's job.** The ceiling's last 0.03 (0.903 against 0.875)
  is the early noise-weighted weight, which needs the phase and the per-arm noise the prefix gives, and that needs a detection.

### Where that leaves a design (nothing built)

1. **Keep holding.** The held weight was right to within 4 degrees in T-029 and scores 0.93 where equal gain scores 0.58; this is settled
   decision 2 and the data repeat it.
2. **Replace `1 + 0j` for the case of nothing held and nothing measured.** The measured candidate is **the Window reference's weight until
   the prefix locks**. Two routes, neither built: run the band reference's solve alongside V2 until the lock (it needs the FFT path the
   RADE references skip, so a CPU cost to measure on the Pi), or give the V2 module a lag-0 cross-spectrum estimate over its own 880 Hz
   band (small, in the module, and the same quantity Window uses). Neither changes the lock rule, so neither adds a false-lock risk.
3. **Not worth doing alone: arm 0 until the lock.** Safe, but no gain, and wrong on three of ten. Worth it only as the fallback if the
   rest is judged too much for a start weight.
4. **Not to be done: weights from a relaxed lock.** The false weights on CW and SSB are too many.

### Not covered

- Ten captures, 120 bins, one day, two antennas; per-capture differences of under 0.03 are noise at 9 to 15 bins. The Window weights are the
  engine's (`run_ref`, cohmin 0.20, flat) with its slew; they depend on the Window tuning of the moment.
- The first 15 s is not the whole of any start: the shipped rule locks in 5 to 47 s. The same schemes over the whole minute differ only
  before the lock.
- The false-weight count is blocks on which the module makes a new weight, not audio the operator hears: with a V2 reference selected on a
  non-V2 signal. It does not say how much a weight on SSB would matter.
- The Window-based scheme was tested by splicing its weight series to the V2 series at the first weight, not in the engine.

## T-036 to T-038: WDSP Null on 40 m, nothing heard - why, measured offline (2026-12-22)

Three captures from `devtest/everything` (`5c4726b7`), 7146.100 kHz LSB, filter −2850 to −150 Hz, 192 kHz,
CTUN off, ADC1 inverted L (arm 0), ADC2 loop (arm 1), split off (the ear WAVs are mono, lag 0, correlation 1.000).

| T | Capture | What the operator did and heard |
|---|---|---|
| T-036 | `captures/divcap-20261222-125538.divc`, `ears-…-125538.{wav,csv}` | Our engine, Sum and Null (Window, −3300 Hz, 900 Hz): boosting and a deep null both heard |
| T-037 | `captures/divcap-20261222-125642.divc`, `ears-…-125642.{wav,csv}` | WDSP Null, various modes: nothing audible |
| T-038 | `captures/divcap-20261222-125743.divc`, `ears-…-125743.{wav,csv}` | WDSP Null, various modes: nothing audible but "some echo" during some Acquires |

The capture records our engine's weight, not WDSP Null's (no WDSP figures are in the file), so what follows
replays WDSP's estimator over the same IQ offline (`anull_ref`); the live weights are **not measured**. (From
`fdee484c` on, DIVCAP builds write WDSP Null's live record beside each capture, LT-044.)

**Which band is the passband.** The capture's I/Q is mirrored against the audio: an LSB −2850 to −150 Hz
filter listens to stream bins **+150 to +2850 Hz** (the estimator is handed the filter's own edges and maps them
itself, as `test_wdsp_null` case 2b checks). Checked here: the level of the ear WAV follows the stream's +150 to
+2850 Hz band (r = 0.51 to 0.58 at the best lag), not −2850 to −150 (r = 0.14 to 0.18). *The first version of this
entry measured the wrong side; the figures below are the corrected ones. The WDSP replays were not affected.*

**1. The estimator is reached and runs; most of the time it stands down, by design.** Replayed with the console's
defaults over all three captures: Floor is "No local noise" for the whole minute (coherence 0.035 to 0.038
against the 0.25 threshold), so W1 = 0 and the output is arm 0 alone; Floor + Combine stays at "No local noise"
and adds arm 1 at about −5 dB (passband within +0.1 to +0.5 dB of arm 0); Passband NNR is "Searching" throughout
(at best a group of 6 of the 8 bins it needs); Passband with Acquire at 2, 20 and 40 s returns to "Press Acquire"
every time. All of these are arm 0 alone, which is what was heard.

**2. Floor mode has nothing to work on.** WDSP's "coherence" is the share of arm 0's power that **one** complex
weight removes across its estimation band: over Floor's band (1.5 to 60 kHz either side) that is 2 to 7 % here
(median of 1 s stretches), as it reports. Floor mode is built for broadband local noise common to both antennas;
these captures have none. With the threshold lowered to 0.02 it acts ("Nulling" on 91 to 97 % of blocks) and the
passband moves by −0.3 to +0.2 dB: no threshold rescues it on this data.

**3. The passband is where the coherent energy is, and WDSP can null it when an Acquire catches it.** In the heard
passband one weight removes 10 % (T-036), 4 % (T-037) and **83 % (T-038)** of arm 0's power (median of 1 s
stretches; at best 90, 36 and 99 %). A Passband Acquire is a snapshot of about 0.2 s that needs at least 8 bins at
per-bin coherence ≥ 0.8 sharing one weight within 15 %. On T-038, Acquire at 1 s found none (best bin 0.42);
Acquire at 30 s found 46 coherent bins, a group of 15 at 0.968, and nulled: the passband **−13.6 dB** against arm 0
(median, −19 dB at best) for ten seconds. It then went to "Holding" (the passband's power rose more than its rule
allows) and kept that weight for the rest of the minute, where it made the passband **+5.7 to +7.6 dB** louder
than arm 0 alone (median, 40 to 60 s): the held weight no longer fitted. Our engine's Null on T-036 (26 blocks):
the passband −8.0 dB (median, −11.6 dB at best), the deep null heard. In our own window (−3300 Hz, 900 Hz) one
weight removes 8 %, 5 % and 25 % (median; 36, 19 and 81 % at the 90th percentile).

**4. The arms are time-aligned.** The cross-spectrum's phase slope is tens of µs at most (−28 to +10 µs over the
bands; one band 88 µs in T-037 at low coherence), cable-length scale, not a frame. No sync event in any replay.

**5. Both engines meet the same imbalance.** Arm 1 is 9 to 16 dB below arm 0. Our Null applied +15 dB on arm 1;
WDSP's acquired weight is |W1/W0| ≈ 3 (+9.5 dB). Nulling a common source costs arm 1's own noise times that gain,
which is what a weight held after the source changes then adds. Whether arm 1 is limited by the receiver's own
noise rather than the antenna's is **not measured**.

**6. The echo is not in these recordings.** Autocorrelation of the ear WAVs over 5 s stretches: the strongest peaks
are 4 to 12 ms at r = 0.1 to 0.3 in all three, T-036 (our engine only) included, i.e. speech pitch, not an echo. It
may have fallen outside these minutes or be too short to show; nothing explains it yet.

**Found on the way:** the console printed "best bin" with `%.0f`, so a coherence of 0.42 read as 0 (fixed in
`fdee484c`).

**Not covered:** WDSP Null's live weights and states; whether the live chain matches the replay; the echo; why the
held weight went wrong after 40 s (what changed in the passband); a capture with a known broadband local noise
source (plan §6 test B), where Floor mode should act.

## T-039: WDSP Null on 20 m with a real shared noise: it finds it, and Combine beats V2 Sum (2026-12-31)

Three captures from `devtest/Joker` (`f4e3ae77`, with local changes), 192 kHz, no attenuation, ADC1 arm 0, ADC2 arm 1, WDSP Null in Floor
mode at its defaults (0.2 s, threshold 0.25, guard 1500 Hz, half-width 60 kHz). This is the broadband local noise
T-036 to T-038 lacked.

| Capture | What |
|---|---|
| `captures/divcap-20261231-174333.divc`, 19.8 s | 14.2547 MHz USB, 150 to 3450 Hz, Combine on. No station found: the passband is at the noise floor throughout |
| `captures/divcap-20261231-174949.divc`, 32.9 s | 14.236 MHz DIGU, N3WT on RADE V2 to 25 s, then noise. Null only |
| `captures/divcap-20261231-175043.divc`, 60.0 s | 14.236 MHz DIGU, N3WT on RADE V2 throughout. Combine on |

Live weights are from `captures/wdsp-null-*.csv`; the `.divc` holds the Manual setting, which was not in use. A replay
(`anull_ref`, same settings) gives the live null's weight to within 0.1 dB and 0.1 deg on 174949.

**1. The null is the right one.** Null alone, live: -4.7 dB, +133 deg, steady to 0.1 dB and 0.7 deg. Best from the raw
I/Q in the passband with no signal: -4.0 to -4.3 dB, +134 to +135 deg. It removes 2.4 dB of the 2.4 to 2.5 dB possible: one
weight can take out about 40 % of ADC1's noise here, the rest is not shared. No dropped frames, no sync events. The source is not identified.

**2. It helped the station.** Output SNR of the V2 signal, from the cyclic prefix, dB:

| Over | ADC1 | ADC2 | null | null + Combine | V2 Sum (replay) |
|---|---|---|---|---|---|
| 174949, 1 to 10 s | 6.8 | 1.6 | 8.0 (live) | 8.1 (replay) | 4.4 |
| 174949, 10 to 24 s | 6.5 | 2.8 | 7.6 (live) | 7.8 (replay) | 5.9 |
| 175043 | 10.0 | 5.2 | 11.0 (replay) | 11.2 (live) | 9.0 |

In 28 pieces of 3 s, all by replay: null over ADC1 +1.1 +/- 0.1 dB (27 better), Combine over the null +0.24 +/- 0.05 dB (25 better),
Combine over V2 Sum +2.5 +/- 0.4 dB (28 better). V2 Sum is below ADC1 alone: its weight takes the two antennas' noise as
independent. Its replay has no engine slew, 1.2 s averaging. N3WT was about 1 Hz off, so the sign fault in the V2
tracker's `weight()` (`tools/rade2-diverse/CHANNELS.md` on `devel/rade2-diverse`) plays no part. The decoder's own log for the 175043 over:
10.7 dB mean, never under 3 dB.

**3. Combine triggers on noise alone.** On 174333 it was combining 14 % of the time (31 episodes) with the passband no
stronger than when it was not. It cost under 0.1 dB of the noise reduction.

**4. Settings**, one changed at a time, replayed over all three:

| Setting | Tried | Result |
|---|---|---|
| Time constant | 0.064 to 5 s | 0.1 to 5 s within about 0.1 dB; 0.064 s loses up to 0.2 dB with Combine |
| Threshold | 0.35, 0.40, 0.45 | the live coherence is 0.36 to 0.42: 0.35 starts to drop out, 0.40 was nulling 13 to 15 % of the time on 14.236 MHz and 73 % on 14.2547, 0.45 never |
| Guard | 300 to 6000 Hz | no difference |
| Half-width | 5 to 90 kHz | 90 no better than 60; narrower wanders more, and with Combine on noise alone combines 45 % of the time at 5 kHz, 26 % at 10 kHz |

The defaults stand.

**Not covered:** other bands, stations or noise sources; Passband and NNR modes; what the noise is; a station whose phase is
close to the noise's, which the null would take down with it.
