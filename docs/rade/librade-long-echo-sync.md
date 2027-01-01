# Review: rade_c's fix for lost sync on long echoes

Of `docs/upstream-pr-long-echo-sync.md` and commit `ede18cb` in our rade_c fork, 2027-01-01. Nothing was changed in rade_c.

**Verdict: sound, and worth sending upstream.** The cause described is right, and off the air Single has 118 > 84 short gaps over 21 recordings with no speech lost (3499 > 3502 s).

Checked here:

- The single-receiver part applies to upstream `main` (`9728c28`) with offsets only, and compiles. rade_c's three `ctest` tests pass in our build of the branch (not on upstream with the patch).
- No false lock in an hour of white noise.
- After an end-of-over frame the receiver goes idle and clears its timing, so the 1.2 s hold does not come into it ([paths.md](paths.md)). A quicker drop (0.3 s when the old timing is down in the
  noise) was tried and gave Dual nothing.

To put right or mention before sending it:

1. **The fallback loop is not wrapped.** With `timing_pi` off, `delta_hat = BETA * delta_hat + (1 - BETA) * delta_hat_g` still uses the unwrapped value, though the test above it is now circular. With `delta_hat` at 2 and the peak
   at 158 the error is -4 and passes, but the average is pulled towards 158. `delta_hat += (1 - BETA) * delta_err` cures it. Dormant: `timing_pi` is on by default, and the timing is normally kept between 40 and 120.
2. **It can stay on the weaker arrival.** As long as the old peak is above 0.45 of the strongest (at most 0.38, at least 0.22) it never moves, even if an arrival over 4 ms away is stronger for good. Say so in the note; it was not seen in our recordings.
3. **The gain is from white-noise simulation at 8 dB.** The recordings could be quoted beside it: fewer gaps, by 29 %.
4. Scope: Dual's half belongs with our branch and not in the upstream request, as the note says.
