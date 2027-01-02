# RADE V2 on two antennas: linked or separate AGCs, and does their gain need matching?

2027-01-02. For piHPSDR and for rade_c: the page stands alone. librade is rade_c `ce4fa98` (Run 3, seed 202) plus PR #50, built by
`tools/rade/build_rade_div.sh`. "The decoder" is the two-antenna one (Dual).

## Answer

- **Separate AGCs cost nothing measurable** against one AGC shared by both antennas.
- **The antennas' gains need no matching** for the decoder. 10 and 20 dB of extra difference, linked or not, changed nothing measurable.
- **This holds because librade levels each antenna itself.** With one gain for both antennas inside librade, 10 dB of imbalance does cost something, and a balanced pair gains next to nothing. So: keep the
  per-antenna AGC.

For piHPSDR: Dual with separate AGCs on Medium; attenuators only against overload; no gain calibration for RADE. Link AGC and Balance ATT are for listening by ear, where the level between the ears carries the image.

## Why

`compute_gain_channel()` in `rade_rx_v2.c` brings each antenna to one level (0.1 s, within +-20 dB). `update_mvdr_combiner()` then estimates signal and noise covariance
over about 24 symbols (0.5 s) and weighs by them, so a steady factor on one antenna cancels. Lock detection uses correlations normalised per antenna, which also do not see gain. What a linked AGC preserves, the level between the
antennas, is taken out there at once.

What gain cannot mend is a poorer **signal-to-noise ratio** on one antenna. That is the open weakness in [paths.md](paths.md) (weak signal, much poorer second antenna), and matching gains does not touch it.

## On the air: 60 m, 13:16 to 14:16 UTC

5368.5 kHz (stations at about 550 km) and 5351 kHz (about 1100 km), AGC Medium with 75 dB maximum gain, Link AGC on for some recordings and off for others. The operator found Dual the better to listen to either way.
That was not measured here.

- **The recordings do not compare linked with separate.** While in sync, antenna 2 was below the level where the AGC starts to act for 76 to 100 % of the time in every recording of 39 s or more: its gain
  was fixed at the maximum, linked or not. Hence the replay below.
- **The noise was balanced by ADC1 10 dB, ADC2 0 dB**: floors within about 0.3 dB where the gaps between overs were long enough to read them. At 0/0 antenna 1's floor was about 10 dB higher.
- **The attenuator cost no sensitivity**: 10 dB of it took antenna 1's floor down by 9 to 10 dB, so band noise set the floor either way.
- With the noise equal, antenna 1's signal was typically 7 to 11 dB stronger: a better antenna for these paths, not a gain error.

## The replay

`tools/rade/score/agc_compare.py` puts the same samples through WDSP's own AGC code (the linked pair is `wcpAGCpair.inc`) with piHPSDR's Medium settings, then `rade_pair.c` and the decoder.
Levels are set so that the AGC regulates on both antennas, also with 20 dB less on antenna 2. Without an AGC the decoder's output was identical, byte for byte, to that of `rade_v2_compare`, up to the last part block.

**Off the air.** Data symbols against the callsign known to be sent, (right - wrong) / all, in windows of 4.5 s; less linked, with 95 % intervals drawn by recording:

| | 60 m today, 12 pieces, 579 windows | older raw I/Q, 19 captures, 133 windows |
|---|---|---|
| Linked | 0.918 | 0.853 |
| Separate | -0.001 [-0.002, +0.001] | -0.002 [-0.009, +0.003] |
| Linked, antenna 2 another 10 dB down | 0.000 [-0.002, +0.001] | -0.003 [-0.008, +0.001] |
| Linked, antenna 2 another 20 dB down | +0.001 [-0.001, +0.003] | -0.001 [-0.008, +0.005] |
| **One gain inside librade**, linked, antenna 2 another 10 dB down | **-0.004 [-0.010, -0.001]** | -0.020 [-0.057, +0.001] |

Time in sync was the same within 1.1 s for all settings. Antenna 2 came in 5 to 10 dB below antenna 1 on 60 m (9 dB above in one), and 1 to 28 dB below in the raw captures, before anything was added.

**With a reference.** Two voices through the 76 measured paths, 152 trials each; ESTOI less linked:

| | equal antennas, +1 dB | antenna 2 8 dB poorer, +3 dB | static crashes, +4 dB |
|---|---|---|---|
| Linked | 0.688 | 0.679 | 0.699 |
| Separate | +0.001 [0.000, +0.002] | 0.000 [-0.001, +0.001] | -0.001 [-0.002, +0.001] |
| Linked, antenna 2 another 20 dB down | +0.001 [-0.001, +0.002] | +0.003 [+0.002, +0.004] | 0.000 [-0.001, +0.002] |
| No AGC | +0.001 [-0.002, +0.006] | +0.001 [-0.001, +0.003] | 0.000 [-0.002, +0.003] |
| One gain inside librade, linked, balanced | +0.001 [0.000, +0.003] | +0.003 [+0.002, +0.004] | +0.001 [0.000, +0.002] |
| **One gain inside librade**, linked, antenna 2 another 10 dB down | **-0.004 [-0.006, -0.003]** | **-0.005 [-0.007, -0.003]** | **-0.004 [-0.006, -0.002]** |

Fast (50 ms) and Slow (500 ms, 1 s hang) AGCs, linked and separate, differ from these by 0.002 or less, all within chance. A first run with other noise gave separate less linked -0.001, 0.000 and -0.001: differences of this size come and go
with the noise, and nobody hears 0.003.

## For rade_c

1. Keep the AGC per antenna. A shared gain needs matched front ends and returns at most 0.003 ESTOI for it.
2. Nothing is asked of the caller about gain between the antennas, as `docs/pihpsdr-integration.md` says. Without an AGC ahead of it, +-20 dB is the limit of librade's own. 30 dB of added difference without an AGC
   gave no sure loss here (raw captures: -0.026 [-0.092, +0.008] in the data symbols), but it is beyond what librade can level: treat it as unsafe.
3. Training need not add a *gain* difference between the antennas. A difference in *SNR* is what matters.

## Limits

- The 1100 km stations give only about 3 minutes (40 windows). They agree with the rest (separate less linked -0.002 [-0.008, 0.000]).
- The 60 m recordings had been through the AGC once already, mostly at fixed gain. The raw captures had not.
- The weights were trained with an AGC per antenna; a decoder trained with a shared gain might use it better. Not tried.
- The crashes are synthetic: two a second, 5 to 40 ms, on both antennas at different strengths.

## Running it

```
tools/rade/score/agc_compare.py sim
tools/rade/score/agc_compare.py air rade-captures/20270102-135843_*_ears48.wav captures/divcap-20270101-170252.divc
```

About three minutes for `sim` with 8 processes. The AGC delays the signal by 8 ms, which shifts the symbol windows of `air`: compare the settings with an AGC only with each other.
