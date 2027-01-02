# librade V2: the frame sync is slow to notice that it is on the wrong symbol

For rade_c (`src/rade_rx_v2.c`), from piHPSDR, 2027-01-01. Checked on `diversity-v2-rx` at `35461ec` (with pull request 50's weights for the
single decoder). Nothing has been changed in rade_c.

## What happens

If samples are lost while the receiver is in lock, and they come to an odd number of OFDM symbols (160 samples each at 8 kHz), it stays in lock with a good SNR
and decodes garbage, for 6 to 26 s in the tests below. Samples go missing when a program changes the receiver's input, or a network or sound card drops some. An even
number of symbols does no harm.

## Why

A V2 frame is two OFDM symbols. `update_frame_sync_decode()`, and `update_frame_sync_decode_diversity()` for two antennas, score each symbol with FrameSyncNet and average the
odd and the even ones separately; the higher average says which symbol ends a frame:

```c
rx->frame_sync_odd = BETA * rx->frame_sync_odd + (1.0f - BETA) * metric;      /* BETA = 0.999 */
```

Each average is updated once in 40 ms, so its time constant is 40 s. They start from 0 at acquisition, so the first decision is quick, but the longer the lock
has lasted the longer it takes the other average to overtake: up to about 40 s x ln 2 = 28 s. Nothing else resets them while in lock. The cyclic prefix, which lock, timing
and SNR come from, repeats every symbol and looks the same on either half.

`BETA` is shared with the timing and frequency loops (`delta_hat`, `freq_offset`), where it runs once a symbol. Those should keep it.

## Proposed change

A constant of its own for the four `frame_sync_*` lines, say

```c
#define BETA_FSYNC 0.98f    /* frame sync (even/odd) averages: 2 s */
```

## Measured

A 40 m recording (`20270101-173327`, the combined signal; the same signal to both inputs of the two-antenna receiver). One symbol cut out after 25, 55, 95 and 145 s: seconds of
bad output (mean |data symbol| under 0.75, in half seconds) in the 39 s after it. The third place has about 4 s that are bad for every value.

| Constant | Time constant | Single | Two antennas |
|---|---|---|---|
| 0.999 (now) | 40 s | 14.5, 18.5, 21.0, 6.5 | 14.0, 22.0, 26.0, 6.5 |
| 0.995 | 8 s | 6.0, 5.0, 9.0, 4.5 | 6.0, 5.0, 9.0, 4.0 |
| 0.99 | 4 s | 3.5, 2.5, 5.5, 2.5 | 3.5, 2.5, 6.0, 2.0 |
| **0.98** | 2 s | 1.5, 1.0, 4.5, 1.5 | 2.0, 1.5, 4.5, 1.0 |
| 0.95 | 0.8 s | 0.5, 0.5, 4.0, 0.5 | 0.5, 1.0, 4.0, 0.5 |

The price would be false changes of symbol on weak signals. 120 s of the same recording with white noise added (SNR in 3 kHz against the recording as it is), mean |data symbol| / frames decoded:

| | as recorded | +3 dB | 0 dB | -2 dB | -4 dB |
|---|---|---|---|---|---|
| Single, 0.999 | 0.982 / 2982 | 0.922 / 2985 | 0.877 / 2971 | 0.835 / 2952 | 0.798 / 2869 |
| Single, 0.98 | 0.982 / 2982 | 0.922 / 2985 | 0.877 / 2971 | 0.835 / 2951 | 0.798 / 2869 |
| Two, 0.999 | 0.981 / 2982 | 0.923 / 2985 | 0.863 / 2971 | 0.814 / 2952 | 0.732 / 2870 |
| Two, 0.98 | 0.981 / 2982 | 0.923 / 2985 | 0.863 / 2971 | 0.815 / 2950 | 0.732 / 2870 |

So 0.98 costs at most two frames in 2950 there; 0.95 begins to add a few changes of symbol at -4 and 0 dB. 0.98 is suggested as the cautious one of the two.

## Before it goes in

- This is one recording, with white noise. Try deep fades and simulated multipath (rade_c's own test set), where FrameSyncNet may be wrong for a second or more on end.
- The reference receiver in Python (radae's `radae_v2.py`) should have the same constant; the C is meant to match it, so a comparison against stored vectors may need updating.
- It concerns the single receiver as well, which is upstream's (freedv/rade_c): worth offering there by itself.

## Meanwhile

On `devtest/Joker` piHPSDR opens librade afresh when it changes the input itself (LC-095, for the two-antenna decoder). Here the input does not change source while RADE
runs, as the ear split is off. Losses piHPSDR does not know about still have the fault, on every branch.
