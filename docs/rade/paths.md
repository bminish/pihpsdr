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

## Results (rade_c `35461ec`)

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

## Open

1. Dual's loss of sync on a weak signal with a poor second antenna: reproduce it at lower SNR, then try leaving a hopeless antenna out of the search (in rade_c).
2. A further training run: unequal antennas at low SNR, and echoes of 1.2 to 2 ms spread, out to 8 ms. Test on this set, train on others.
