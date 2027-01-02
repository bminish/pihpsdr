# The radio path of a RADE V2 signal, measured

`tools/rade/score/rade_paths.py` (2027-01-01). It says which echoes a V2 recording had on each antenna, and keeps such paths so that other
speech can be sent through them.

```
tools/rade/score/rade_paths.py measure rade-captures/*_ears48.wav                   # a table, over by over
tools/rade/score/rade_paths.py measure REC_ears48.wav --save SET.npz --append       # and keep the paths
tools/rade/score/rade_paths.py show tools/rade/score/paths/hf-20270101.npz
tools/rade/score/rade_paths.py check                                                # its own test
tools/rade/score/score_v2.py sim --paths tools/rade/score/paths/hf-20270101.npz --ref comb.pr50 [--flat] [--dual NAME=CKPT.pth]
```

It needs librade from `tools/rade/build_rade_div.sh`, numpy and scipy; `check` and `score_v2.py` also rade_c's training environment, which they only read.
The recordings must have an antenna per ear (Capture in Dual or Both).

## How it works

V2 sends no pilots. What the two-antenna decoder makes of the speech is encoded and modulated again (`rade_v2_reencode`); that is very nearly what the station
sent, so comparing it with what each antenna received gives the path at the 14 carriers, every 0.24 s.

## What to trust

- Echoes closer than about 1.1 ms are seen as one (V2 is 875 Hz wide). Known echoes come back mostly within 0.3 ms and 10 % of the power, at worst 0.6 ms and 15 % (`check`).
- *spread* (rms delay) is the middle value of 7 s stretches. The list of echoes is over the whole over and so also holds changes of timing: on
  some overs another path became the strongest.
- A steady difference between the sender's sample clock and ours is taken out and given in ppm, but only when the echoes get clearly sharper by it and both halves
  of the over agree. In simulation nothing was invented in 60 overs without a shift of timing; 90 ppm was found within 10 ppm in all overs of 60 s or more, but missed in 12
  of 20 of 25 s. A jump in the delay halfway gave a false 25 to 30 ppm in 5 of 20 overs of 120 s: take figures that small as doubtful.
- Only what was decoded is measured: the worst fades are missing.
- The recordings are behind the AGC. Linked, it keeps the difference between the antennas and evens out slow fades common to both.
- Speech sent through a saved path and measured again gives the same path: correlation 0.92 to 0.97 over carriers, antennas and time (20 paths tried).

## The test set `hf-20270101.npz`

43 overs of 20 s or more, 43 minutes, from 14 recordings of 2027-01-01, 16:48 to 20:22 UTC. **For testing only: do not train on it.** It holds the paths, not the signals,
and no callsigns. Each antenna's mean power is set to 1; the noise is added by the scorer.

| Band | Overs | Minutes | Spread, mean (range) | Antennas' phase differs over the band by | Fades alike on both | Deep fade: one weight / a weight per carrier |
|---|---|---|---|---|---|---|
| 160 m | 18 | 16 | 1.17 ms (0.66-1.99) | 20 deg | 0.65 | 7.4 % / 4.8 % |
| 80 m | 20 | 22 | 0.78 ms (0.00-1.52) | 37 deg | 0.26 | 6.7 % / 2.7 % |
| 40 m | 5 | 5 | 0.27 ms (0.00-0.46) | 18 deg | 0.49 | 3.9 % / 2.0 % |

A deep fade is more than 10 dB under the over's mean. The scorer sorts overs by spread: *one path* under 0.35 ms (6), *echoes* (23), *long echoes* from 1.2 ms (14).
It is one afternoon and evening at one station with one pair of antennas.

## 160 m, 20:10 to 20:22 UTC: a hard path and a threshold signal

One recording (`20270101-201002`, decoder Both, AGC linked), two stations. Only the strong one is in the set; the other was never decoded for long enough to measure.

**The strong station** (+1 to +2 dB in the log) has the widest spread measured so far: 1.2 to 2.0 ms, with 3 to 6 echoes, the last 4.5 to 8 ms after the first path. Its sample clock is 95 to 115 ppm
from ours in all four overs, which agrees, unlike the earlier attempts at this. Dual and Single came out level: the log view's "right" is 0.92 and 0.93 over 185 s, 0.87 and 0.90
over 67 s. That is what the test set says of long echoes.

**The weak station** (Single -4 to -8 dB in the log; antenna 2 mostly 4 to 9 dB worse than antenna 1) is the first clear loss for Dual. Replayed, over the same 6 minutes:

| Decoder | Fed with | Speech decoded |
|---|---|---|
| Single | Diversity Sum | 133 s |
| Single | antenna 1 | 103 s |
| Single | antenna 2 | 8 s |
| Dual | both antennas | 82 s |
| Dual | antenna 1 on both inputs | 104 s |
| Dual | Diversity Sum on both inputs | 132 s |

So Dual decoded less with both antennas than with the better one alone. Fed the same signal as Single it holds on as long, so the time is lost to antenna 2, not to the
decoder's weights. librade weighs the antennas by quality when it looks for a signal, but an antenna with only noise still gets a share; that this is the cause is likely, not shown.
Its confidence on those frames stays lower than Single's (0.57 against 0.68) even then.

## Results (rade_c `35461ec`, before the fixes below)

The two-antenna decoder (Run 2B) against the single one (PR #50) on the two antennas added with one weight, as Diversity Sum does in principle. ESTOI is intelligibility, 0 to 1.
+1 dB with 2 voices, -2 dB with one:

| | ESTOI, Dual less Single [95 %] | Dual better in |
|---|---|---|
| +1 dB, as measured, all | +0.010 [+0.003, +0.021] | 59 of 86 |
| one path | +0.008 [+0.003, +0.013] | 10 of 12 |
| echoes | +0.016 [+0.004, +0.035] | 32 of 46 |
| long echoes | +0.002 [-0.006, +0.010] | 17 of 28 |
| +1 dB, the same fading without echoes (`--flat`), all | +0.017 [+0.003, +0.028] | 73 of 86 |
| long echoes, without them | +0.021 [+0.016, +0.027] | 26 of 28 |
| -2 dB, antennas equal, all | +0.006 [-0.015, +0.021] | 33 of 43 |
| -2 dB, antenna 2 7 dB worse, all | **-0.029 [-0.053, -0.011]** | 13 of 43 |

Word errors show no sure difference in any of the four runs. So:

- At usable strength Dual is a little clearer, and that lead is gone on long echoes.
- With a weak signal and a much poorer second antenna Dual is worse. In simulation the speech suffers, but both decoders stay in sync equally (84 %); the
  lost sync heard on the air is **not reproduced** here.

The single decoder's signal here comes from a stand-in, not from our Diversity engine, and the noise is white and separate on each antenna.

## Later the same night: 1892 kHz, stations at 109 and 568 km

`hf-20270101-night.npz`: 33 overs of 7 s or more, 13 minutes, from 20:47 to 22:55 UTC (5 recordings). A test set like the other; do not train on it.

In the two recordings from 22:43 (values are means over time):

| | 109 km, 10 overs | 568 km, 12 overs |
|---|---|---|
| Spread | 0.94 ms | 1.05 ms |
| Fades alike on both antennas | 0.30 | 0.53 |
| Antennas' phase differs over the band by | 33 deg | 21 deg |
| Deep fade: one weight / a weight per carrier | 5.1 % / 2.3 % | 4.9 % / 2.4 % |

**The near station is a likely NVIS path.** On nearly every over antenna 2 has a weaker arrival (6 to 19 %) 2.2 to 2.5 ms *before* the strongest, and another 2.6 to 2.9 ms after it.
Ground wave, one hop and two hops at 109 km from a virtual height of 390 to 430 km would be 2.3 to 2.5 and 2.6 to 2.9 ms apart. The far station mostly has two
arrivals, 2.5 to 2.8 ms apart; one and two hops at 568 km give 2.3 to 2.6 ms from the same height. Two geometries agree on one height; the ionosphere was not measured.
The antennas fade least alike on the near station, which is where a second antenna should help most.

### Candidate for later: a change of transmit antenna

`20270101-225553_1892kHz_RADE-V2` (22:55:53 UTC, 9.6 minutes, the same two stations, decoder Dual; `_ears48` and `_comb8` are there). **Not scored and in no set yet.** The operator of the far
station changed transmit antenna part way. Level at the receiver before the AGC, from the log (relative dB, antenna 1, 10 s medians):

| | to 289 s | 336 to 347 s | from 408 s |
|---|---|---|---|
| Far station | -71 to -78 | -78 | -83 to -88 |
| Near station | -81 to -86 | | -76 to -86 |

The far station is about 12 dB down from 408 s and the near one is not, so it is the antenna and not the band. The change is between 289 and 408 s; on which side of it the short over at 336 s lies cannot be told.
The second arrival is as strong as the first in the last long over (506 s: 43 % and 45 %, against 64 to 85 % for the first before), but the share of late energy varied from 5 to 54 %
within the earlier overs too, so a change of multipath is suggested, not shown. Fading is no clearer. Useful later as one path at two levels.

## The newer rade_c (`7df95c0`) against `35461ec`

Two fixes to the receiver: for long echoes (`ede18cb`, both decoders; see [librade-long-echo-sync.md](librade-long-echo-sync.md)) and for a weak second antenna (`91c1ca1`, Dual).

| | Old | New |
|---|---|---|
| Gaps of under 3 s in the speech, 21 recordings: Single | 118 | 84 |
| the same, Dual | 124 | 96 |
| Speech decoded, Dual | 3468 s | 3514 s |
| Threshold station of 20:10, Dual (Single: 135 s) | 98 s | 124 s |
| Simulated, -5 dB and antenna 2 7 dB worse: Dual in sync (Single: 79 %) | 67 % | 76 % |
| False locks in an hour of noise | 0 | 0 |

ESTOI, new less old, same voices and paths [95 %]:

| | Dual | Single |
|---|---|---|
| +1 dB, `hf-20270101` (86 trials) | 0.000 [-0.003, +0.002] | 0.000 |
| +1 dB, 11 overs of tonight (44) | **-0.011 [-0.024, -0.001]** | +0.008 [0.000, +0.021] |
| -2 dB, antenna 2 7 dB worse (43) | +0.006 [-0.006, +0.022] | +0.001 |
| -5 dB, antenna 2 7 dB worse (43) | +0.040 [-0.001, +0.083] | +0.003 |

So it holds lock better and the speech is otherwise the same, but for one small loss for Dual on tonight's paths, just outside chance and not explained. With a much poorer second antenna Dual is still
worse than Single (-0.024 at -2 dB, -0.052 at -5 dB): the lost sync is mostly cured, the decoding is not.

**Turn-arounds.** Bad seconds in the first 3 s of an over, 36 starts in three recordings of 1892 kHz:

| | Old | New |
|---|---|---|
| Dual, end-of-over frame received (27) | 0.47 | 0.46 |
| Dual, not received (9) | 0.34 | 0.67 |
| Single, received (24) | 0.23 | 0.31 |
| Single, not received (12) | 0.28 | 0.23 |

The end-of-over frame resets the receiver, so on good signals the fix's longer hold (1.2 s) costs nothing. Without it Dual may start 0.3 s later; 9 starts are too few to be sure.

## Run 3 (rade_c `f474fda`, 2027-01-02) on the 160 m captures

Run 3 changes the weights of the two-antenna decoder only. Run 2B's weights were loaded into the same receiver, so the two differ in nothing else. Single is pull request 50 on Diversity Sum.
Run 3's training mix was set from a summary of these same captures (not from the paths themselves), so this is not a fully independent test.

**Off the air**, all 16 captures of 1867 to 1984 kHz from 16:48 to 00:01 UTC. Data bits checked against the callsign that was sent, (right - wrong) / sent, 89 overs, 72 minutes; and Whisper's mean log
probability on the 71 English overs of 8 s or more (nearer 0 is better):

| | Single | Run 2B | Run 3 | Run 3 less 2B [95 %] | Run 3 less Single [95 %] |
|---|---|---|---|---|---|
| Data bits | 0.870 | 0.875 | 0.870 | -0.005 [-0.008, -0.002] | 0.000 [-0.006, +0.006] |
| Whisper | -0.499 | -0.500 | -0.481 | +0.019 [+0.003, +0.038] | +0.018 [+0.002, +0.035] |
| Whisper, station at 109 km (18 overs) | -0.583 | -0.514 | -0.512 | +0.002 [-0.029, +0.036] | +0.071 [+0.027, +0.124] |

**With a reference**, two voices through the 51 paths of 160 m in both sets, 102 trials each, ESTOI (Single on the stand-in for Diversity Sum):

| | Run 3 less 2B [95 %] | Run 3 less Single [95 %] |
|---|---|---|
| +1 dB, all | +0.004 [+0.002, +0.006] | +0.001 [-0.005, +0.006] |
| +1 dB, long echoes | +0.008 [+0.005, +0.012] | -0.003 [-0.018, +0.008] |
| +6 dB, all | +0.001 [-0.001, +0.003] | -0.008 [-0.014, -0.002] |
| +6 dB, long echoes | +0.006 [+0.002, +0.010] | **-0.020 [-0.029, -0.013]** |
| -2 dB, antenna 2 7 dB worse | +0.006 [+0.003, +0.009] | **-0.020 [-0.027, -0.013]** |

Word errors do not separate Run 3 from Run 2B anywhere. Against Single, Run 3 makes more at +6 dB (+0.074 [+0.025, +0.123]) and at -2 dB (+0.097 [+0.051, +0.140]), and no more at +1 dB.

So Run 3 is a small step forward in the speech, most on long echoes and with a poor second antenna, where it was aimed, and the data bits are a hair worse. It does not close the gap to Single there. Off the air
Dual is level with Single or a little better, and clearly better on the near station; in simulation it is level or worse. The simulation leaves out interference and uses a stand-in for Diversity Sum, so the
two need not agree, but which of the two causes it is not known.

## Run 3, seed 202 (rade_c `ce4fa98`, 2027-01-02)

rade_c trained Run 3 three times from different random starts and now ships seed 202 instead of seed 42 (`f474fda`, above). Only the weights of the two-antenna decoder changed. In rade_c's own test
the three are alike (spread 0.001 to 0.002 in the group means), 202 being slightly the best. Here, both in the same receiver, same captures and paths as above:

| | Seed 202 less seed 42 [95 %] | Seed 202 less Single [95 %] |
|---|---|---|
| Off the air, data bits, 74 overs (all three 0.872) | 0.000 [-0.002, +0.002] | 0.000 [-0.008, +0.007] |
| Off the air, Whisper, 58 overs | -0.018 [-0.047, +0.005] | -0.006 [-0.036, +0.027] |
| ESTOI, +1 dB | +0.001 [0.000, +0.002] | +0.008 [-0.001, +0.020] |
| ESTOI, +6 dB | -0.001 [-0.002, 0.000] | -0.004 [-0.016, +0.009] |
| ESTOI, -2 dB, antenna 2 7 dB worse | -0.001 [-0.002, +0.001] | **-0.023 [-0.029, -0.016]** |
| Word errors, +1 dB | -0.003 [-0.040, +0.035] | +0.002 [-0.039, +0.043] |
| Word errors, +6 dB | -0.013 [-0.049, +0.022] | +0.052 [+0.006, +0.096] |
| Word errors, -2 dB, antenna 2 7 dB worse | +0.017 [-0.027, +0.060] | **+0.156 [+0.100, +0.211]** |

**The two seeds cannot be told apart here**, so the results above hold for 202 too, and another seed is not the way to close the gap to Single. Whisper is without the 8 overs of DJ3KJ, a threshold signal
of which it makes nonsense with every decoder; with them it is +0.056 [-0.025, +0.167] over seed 42, also no sure difference. The overs were cut, and perhaps the voices chosen (brian_g8sez, w0atn_phyllis),
a little differently from the section above: compare within a table, not between the two.

rade_c also looked at a weight per carrier in place of one for the whole signal and decided against it: even with the channel known exactly it was worse on long echoes. What it found instead is that a steady carrier
in the passband as strong as the signal costs librade its lock before the antennas are combined; it suggests a notch ahead of the decoder (rade_c `docs/plan-per-carrier-combining.md`; not checked here).

## Open

1. Dual with a weak signal and a much poorer second antenna: still worse than Single after `91c1ca1`, now in the decoding and not in the sync. For training.
2. Run 3 was that further training run: a little better, but Single is still ahead in simulation with a weak, much poorer second antenna and on long echoes at good SNR. Find out why before training again: compare with Single on
   what Dual's own combiner makes of the antennas, and with the real Diversity Sum in place of the stand-in.
3. The recording with the change of transmit antenna, above: to be taken in.
4. Score Run 3 (seed 202 as shipped) on captures from another day; its training mix was set from a summary of these.
