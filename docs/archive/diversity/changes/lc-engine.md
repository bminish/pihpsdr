# Engine, combiner and threads

Changes to how the two arms are fed, combined, held and reset, outside any one reference.

Part of the local-change register: [changes.md](../../../changes.md).

> **2026-10-15:** every change in this file is in `upstream/TEST`, except any listed as deferred or dropped in the [register](../../../changes.md#register): LC-001 to LC-047 since `f05546e3` (2026-10-08) and LC-048 to LC-058 since `07ae1f56` (2026-10-15). The text below is the record of what each is and why; "goes upstream", "for a PR" and "Local" in it describe the state before that. See [upstream-reconcile.md](upstream-reconcile.md).

---

<a id="lc-007"></a>

## LC-007 — Hold stays on until the operator releases it

**Why.** A held weight is something an operator may want to keep on
purpose:

- to **hold a null on local interference** (a noisy appliance, a
  neighbour's PLT) while retuning or changing mode; or
- to **hold a peak that favours one direction**, instead of letting the
  loop follow whatever happens to be strongest.

Upstream releases Hold as soon as the Diversity menu is closed, which
makes both impossible.

**Change.** Hold now survives closing the menu, retuning and mode
changes. It is released only by the Hold button, or by switching
diversity off and on. `radio_set_diversity()` releases it only on a
real change of state. The server calls that function for every
diversity command a client sends, including manual gain and phase
moves, and those must not release Hold. The Hold button shows the real
state when the menu opens, and follows it if Hold is released from
outside the dialog.

**Trade-off.** This reverses a deliberate upstream choice. Upstream
released Hold because there is no indicator for it outside the dialog,
so a forgotten Hold stops the loop with nothing on screen to explain it.
If upstream resists, an indicator outside the dialog would answer that
objection.

---

<a id="lc-022"></a>

## LC-022 — Moving RX1's ADC restarts the statistics (dropped)

**Dropped 2026-10-07.** Ported from `4299eb6d` (`feature/auto-diversity`);
re-expressed 2026-10-05 on upstream `5db64949`, then dropped as not worth
a change of its own. Its capture-format part is LT-011, kept.

**Problem.** The combiner forms z = z0 + w·z1 with arm 0 at unit gain,
and every way the loop gives up resolves to w = 0: arm 0 alone. Both
protocols forced ADC1 to DDC0 and ADC2 to DDC1 while diversity runs, so
arm 0 was always ADC1. An operator on ADC2 with nothing on ADC1 got a
dead arm 0 when they enabled diversity: 8.79 s of a minute at 26.4 dB
below the live antenna on capture `112712` (Finding 56).

**What upstream took.** `5db64949` maps DDC0 to the ADC RX1 is set to
and DDC1 to the other one, in both protocols, and RX2 takes DDC1. That is
the same cure, done at the source. Our original change exchanged the
pair in `rx_add_div_iq_samples()` and in each protocol's feed to RX2;
kept, it would exchange them a second time and put arm 0 back on ADC1.
Those hunks were dropped on 2026-10-05.

**What was left, and why it went.** A `swap` field in the analysis
context and `div_arm_swapped()`, so that moving RX1's ADC while diversity
runs threw the statistics away. Moving it is rare, and the averages turn
over at the Averaging time (seconds), so without the restart a stale
weight stands for a few seconds and corrects itself. The only other users
of `div_arm_swapped()` were LC-034 and LC-044, which only ever needed
"is this ADC RX1's?", that is `receiver[0]->adc`, the same idiom as
upstream's own attenuator sliders. Both now use that, so LC-034 and
LC-044 apply to bare `upstream/TEST` without this, and LT-011 reads
`receiver[0]->adc` for its capture flag, which now only describes the
recording. dl1ycf, on `5db64949`, was wary of the arm handling for the
same reason: the ADC number does not say which IQ pair a thing belongs to.

**Note.** With RX1 on ADC2, the RX menu's ADC control has an effect
while diversity is on: it decides which port the loop fails towards. It
does not stop the loop failing deaf (Finding 56's guard is not ported).
Moving it with diversity on does not restart the statistics.

---

<a id="lc-023"></a>

## LC-023 — The transmit gap and reset requests stop racing the threads

The fault part of `67b211e3` (`feature/auto-diversity`).

**Problem.** `diversity_auto_gap()` runs on the GTK thread, from
`rxtx()`, and zeroed `fillptr`, the protocol receive thread's fill
position, so the store could land mid-block. `reset_requested` was a
test-and-clear flag, which loses a request raised between the worker's
read and its clear.

**Change.** Both are generation counters bumped by the GTK thread. The
sample path restarts its block and counts the gap itself on its first
sample after a change, exactly on the boundary; the worker compares the
reset counter with its own copy. `rxtx()` signals the gap on both edges,
from the top of the function, so samples that arrive between the RX→TX
call and the stream stopping are discarded before post-TX samples join
them.

**Not taken.** The feature commit also rewrote the analysis queue as a
lock-free ring with a semaphore. With the gap on the sample thread the
mutex has no third writer, so that is an optimisation, not a fix.

---

<a id="lc-027"></a>

## LC-027 — An operator reset clears the statistics on the worker

**Problem.** `diversity_auto_reset()` runs on the GTK thread (menu
callbacks, `rxtx()`) and called `div_reset_stats()` directly. That zeroes
more than the transform accumulators the worker only adds to: the
smoothed noise floors, the noise ratio and the key-detection minimum,
with their valid flags, which the worker reads and writes in place.
Zeroed under a worker half way through an update, a floor could be
rebuilt from zero and marked valid, and a wildly wrong noise ratio
smoothed into the Sum weight over seconds.

**Change.** It only bumps `reset_gen`; the worker calls
`div_reset_stats()` with `rade_corr_reset()` before its next block, as
LC-023 arranged for the correlator. With diversity stopped nothing is
lost: `diversity_auto_start()` resets everything itself.

**Checked.** Replays with recorded resets are bit-identical.
`test_rates` (LT-013) fires resets from another thread every 0.7 ms and
finds the floor valid after all 47 blocks; with the old code, after none.

---

<a id="lc-030"></a>

## LC-030 — Level output: the combined output held at one antenna's level

**Why.** `receiver.c` forms z0 + w·z1 with arm 0 at unit gain, so the
output is louder than one antenna by whatever the weight does: a median
+2.1 dB in Sum, and +20 dB the moment Best hands over to arm 1. That rise
is not signal, and an AGC hears it as the band getting louder.

**Change.** `div_norm` scales the output back to arm 0's level over the
passband, from the passband powers and cross-power smoothed at 1 s and
the weight in force, recomputed whenever the weight is written, clamped
to −40..+6 dB. Not in Null or on RADE V1; 1.0 whenever the engine is
stopped. "Level output" on the menu's top row turns it on and off
(default on, saved), greyed whenever it is not acting: diversity off,
Manual, Null, RADE V1, or a remote client.

**Measured.** One multiplier, so SNR is unchanged. Median over 39
captures (`score_level.py`): Sum +2.07 → −0.08 dB over one antenna, Best
+8.85 → 0.00 (ninetieth percentile +22.1 → 0.00); Best's block-to-block
steps over 3 dB 1175 → 774. `test_window`: a Sum that raised the level
+4.2 dB comes out at 0.00, Null untouched.

**Since LC-055:** the menu tick and the saved setting are gone; the level
is held wherever it applies, as listed under [LC-055](#lc-055).

---

<a id="lc-035"></a>

## LC-035 — Comments name the ADCs ADC1 and ADC2, as the hardware does

**Change.** ADC0 → ADC1 and ADC1 → ADC2 in every diversity comment:
our own files, and the diversity comments of ours in `radio.c` and
`client_server.c`. Two header comments that called
arms ADCs (`div_auto_arm_db`, `_pick`) now say arm 0 / arm 1. Comments
only. Upstream's own non-diversity text is left alone (see [open-items.md](../../../changes/open-items.md#flagged-for-a-later-patch)). Its line dependencies are textual only: it rewords
comments other LCs added.

---

<a id="lc-037"></a>

## LC-037 — The weights start at unity, not 1 + 1j

**Problem.** `radio.c` initialised both weight pairs to `cos = 1.0`,
`sin = 1.0`:
```c
double man_div_cos = 1.0;   double man_div_sin = 1.0;
double auto_div_cos = 1.0;  double auto_div_sin = 1.0;
```
That is +3.0 dB at 45° on arm 1, while the gain and phase declared
beside them are 0 dB and 0°.

**How it happened.** `3d3bb23b` (2019-07-25, "gain+phase rather than
I+Q") replaced the rotation arrays `i_rotate[2] = {1.0, 1.0}`,
`q_rotate[2] = {0.0, 0.0}` (unity) with scalars and wrote the Q factor
as 1.0. It was masked for seven years: switching diversity on
recomputes cos and sin from gain and phase (`radio_calc_div_params()`),
and the props file restores a consistent pair. `4865d602` (2026-09-27)
split the weight into manual and automatic halves. The manual half is
still masked. The automatic half is not recomputed or saved, so it
started at 1 + 1j.

**Effect.** A degraded starting weight, nothing more. From program
start until the loop writes its first weight, the combiner applies
1 + 1j instead of 1 + 0j, and the automatic readout says 0 dB / 0°
while it does:
- On Window, Carrier and FSK/Digital the first solve replaces it within
  seconds.
- On RADE V1 it stands until the first lock, but it does not delay the
  lock: the correlator works on the two raw arms, not on the combined
  output.
- In Best it stands while the antenna readout is invalid.

The tracked readout, seeded from `auto_div_gain` by `div_reset_stats()`,
was wrong in the same way.

On a fading HF channel a non-optimal fixed combination of two antennas
usually costs little against the better one alone. It was worth fixing
because it is wrong and costs two characters, not because it was
measured to cost much. It has not been measured.

**Change.** `man_div_sin = 0.0` and `auto_div_sin = 0.0`, matching the
gain and phase beside them.

**Why nothing caught it.** The harness and `run_ref` start their own
weight at 1 + 0j and don't link `radio.c`. Found by reading the code.

**Checks.** Applies to bare `upstream/TEST` and builds; reverts from the
tip; the suite passes. For dl1ycf: see
[menu-notes-dl1ycf.md](../../menu-notes-dl1ycf-to-LC-058.md).

---

<a id="lc-041"></a>

## LC-041 — The ear split's two AGCs share one gain, set by the stronger arm

**Branch.** `test/binaural-agc-link` only: it needs the ear split, which is
not on `TEST`. As landed (trailers to be added at the next rebase, see
[open-items.md](../../../changes/open-items.md#flagged-for-a-later-patch)): `92dd3bf5`,
`2dd0e077`, `e798f1d1`. Now on `feature/diversity-binaural`
(`test/binaural-agc-link` is in `history/`): `f891b9e4`, `911a30ac`,
`e5e996a5` as of 2026-12-29; LC-081 (`0f85d95a`) fixes its unlink.

**Problem.** Under the ear split RX1 and RX2 are two WDSP channels, each
with its own AGC, so the ears' gains move independently. Per-symbol
combining of an OFDM mode needs both ears at the same gain at every
instant, and the stereo image should not move with one ear's fading.

**Change.**
- **Paired AGC.** The state machine runs once per sample on the *larger*
  of the two arms' look-ahead peaks and back-averages, and the one gain
  is applied to both delayed samples. The stronger arm sets the gain and
  is held at the output target, so it does not clip; the weaker ear comes
  out lower by the difference. (The first version drove it from the
  average, which let the stronger arm run up to 6 dB over target.)
- **Additive in WDSP.** `wdsp/wcpAGCpair.inc` is new and holds all of it,
  including `SetRXAAGCLink()`. Since WDSP 2.20 (`864789db`) the AGC's
  struct is private to `wcpAGC.c`, so the file is included at the end of
  `wcpAGC.c` rather than compiled alone (it was `wcpAGCpair.c` before).
  `wcpAGC.c` is the original single AGC plus the `pair`/`slot` fields, two
  declarations, one-line hooks in `xwcpagc()` and `destroy_wcpagc()`, and
  the `#include`. `iobuffs.c` gains `fexchange0_submit()` and
  `fexchange0_collect()` as new functions, so both channels can be inside
  the AGC at once. The per-sample arithmetic in `wcpAGCpair.inc` is a
  **copy** of `xwcpagc()`'s: if upstream changes it, the copy follows by
  hand.
- **Feeding.** With the link up the ear that fills first stashes its
  block; the second submits both, collects and processes RX1 then RX2.
  `rx_link_agc()` orders its two steps so that the feeding mode and the
  WDSP link never disagree: pair-feed first when linking, unlink in WDSP
  first when unlinking.
- **A partner that is not running.** A linked channel whose partner is
  off, slewing down or bypassed runs alone at once. The rendezvous also
  has a 100 ms timeout, for a partner that stops in that instant.
- **Menu.** A "Link AGC" tick (LC-042 puts it on its row), default on,
  saved as `diversity_agc_link`, greyed when Audio is Summed or on a
  client. Taking effect at once.

**What went wrong on the radio, and was fixed.** Leaving binaural hung:
the input overflowed and the GTK thread never returned. A stack dump
showed the GTK thread in `SetRXAAGCLink()` waiting for a channel lock, one
worker in the AGC rendezvous holding it, and the DDC thread feeding the
ears one after the other. The old order stopped pair-feeding first, so
each ear's AGC waited out its timeout for a partner fed only afterwards,
every block, and the worker retook the lock before the unlink could.
Fixed by the ordering above. Related: a worker waiting on a partner that
was off cost the 100 ms on every block; the running check removes it.

**Also in the commit (to split at the rebase).** `e798f1d1` carries the
AGC slider's fast path too: `rx_set_agc_gain()` sends only the gain (the
slider had made 7-8 `csDSP` waits per event, twice under the split), and
`radio_set_agc_gain()` applies the first event at once and then only the
newest value every 50 ms. Smooth with the link off and laggy with it on
was the report. It is a separate change and should be its own LC.

**Evidence, and what is not shown.**
- `T-023`, `T-026`, `T-027` (`docs/test-findings.md`): in the per-ear
  WAVs the louder ear holds near one level while the quieter ear moves
  more. That is what a shared gain driven by the stronger arm gives, and
  not what two independent AGCs give, but **the file does not record the
  link** and it is not proof.
- Not shown: a WAV recorded beside a capture, where the ear-level ratio
  would follow the arms' power ratio with a shared gain.
- Tested in a two-thread harness (linked gains identical under a one-arm
  burst, diverging unlinked) before it ran on a radio; the harness is not
  kept in the repository.
- Settled decision 1 (no timeout) is about the diversity engine's hold; the
  100 ms here is a safety in a rendezvous between two audio threads, and is
  not something a measurement chose.

---

<a id="lc-044"></a>

## LC-044 — An attenuator step moves the weight by the right arm

**Why.** `diversity_auto_att_changed(a, delta)` feeds a step of one
step attenuator forward into the weight, so the combined audio does not
step. `a` is an ADC index, and the function took index 1 to be arm 1.
Arm 0 is the ADC RX1 is set to, so with RX1 on ADC2 it had it the wrong
way round: the weight moved by delta in the wrong direction and the loop
(or Hold, or the manual weight) started 2 x delta dB out. Not measured;
found by reading the call after `5db64949` began passing an ADC index.
It was already wrong while the arms were exchanged by our own earlier
code.

**Change.** `arm = (a == receiver[0]->adc) ? 0 : 1`. With RX1 on ADC1 nothing
changes. (The header comment on `div_auto_arm_db` that still said the
arms are exchanged was corrected in LC-035, where it was written, so
this commit is the one line.)

**Checks.** Applies to bare `upstream/TEST` alone. The harness does not
call `diversity_auto_att_changed()`, so nothing in the suite covers it.


---

<a id="lc-048"></a>

## LC-048 — Two stale comments found by the 2026-10-08 reconcile

**Change.** Comments only, in `diversity_auto.h` and `diversity_auto.c`.

- `diversity_auto.h`'s description of the combination said z0 comes from
  "ADC0 (main antenna)" and z1 from "ADC1 (aux antenna)". LC-035 renamed
  the ADCs in the comments it knew of and missed this one, and it was
  already wrong in substance since `5db64949`: z0 comes from the ADC RX1 is
  set to (ADC1 unless RX1 is on ADC2), z1 from the other.
- `diversity_auto_restore_state()` said the mode was "not restored until
  after this runs". That was true of where LC-001 called it, and not of
  where upstream calls it (after `vfo_restore_state()`). What actually
  matters is that no receiver exists yet, so
  `diversity_auto_mode_changed()` has not announced a mode, at either
  place. The comment says that.

**Checks.** Builds, `make -C test/diversity run` passes. No code change.

---

<a id="lc-055"></a>

## LC-055 — Level output is always on where it applies

**Why.** LC-030 added the output-level normaliser with a menu tick,
default on, kept as a runtime control because the AGC interacts with it
(an operator choice, not a test switch: see
[noise-floor-refactor.md](../noise-floor-refactor.md)). The owner decided
on 2026-10-08 that it is simply how diversity behaves: no tick, no
setting. A control that only matters in some modes, and is greyed in the
rest, was one more thing to explain for something nobody should want off.

**Change.**
- `diversity_menu.c`: the "Level output" check button, its callback, its
  greyed-out logic (`div_level_sensitive()` and its six calls) are
  removed. The freed cell on the top row stays empty.
- `diversity_auto.c/.h`: `div_auto_normalise` is removed, so
  `div_norm_refresh()` no longer asks it. The props key
  `diversity_auto_normalise` is no longer written or read; a file that
  still holds it is ignored, so an operator who had unticked it now gets
  the level held. Nothing was on the wire, so no protocol change.
- Tests: `test_window` takes its "without" figure from the same run (the
  output before `div_norm` is applied), and gains a RADE V1 case.

**When it applies.** `div_norm` is computed, and applied by `receiver.c`,
when **all** of these hold:

| Condition | Detail |
|---|---|
| The engine runs on this machine | A standalone radio, or the radio side of client/server. Diversity enabled. |
| Objective is **Sum** or **Best** | The two that combine or choose between the antennas. |
| Reference is **Window**, **Carrier**, **FSK/Digital** or **CW** | Every reference that runs the block transform the powers come from. |
| At least one block has been transformed since the engine started, was reset, or the reference changed | Until then `div_norm` is 1.0. |

Then the output is scaled back to arm 0's level over the operator's
passband, from the passband powers and cross-power smoothed at 1 s and
the weight in force; recomputed whenever the weight is written (so a Best
switch or a slew step is levelled in the same block); clamped to 0.01..2.0
(-40..+6 dB). It keeps acting while the loop is holding, and between
blocks that skip the transform it keeps the last powers.

**When it does not apply** (`div_norm` is 1.0, or is not used):

| Case | Why |
|---|---|
| Diversity off, or the engine stopped | `diversity_auto_stop()` sets 1.0; there is no combiner. |
| **Manual** | `receiver.c` applies `div_norm` only on the auto path; the manual weight is the operator's. |
| **Null** | Making the output quieter is its purpose (`div_norm_refresh()`). |
| **RADE V1** | It never runs the transform the powers come from; the weight is the correlator's own. Output stays about +4.6 dB over one antenna in the synthetic test. |
| Before the first transformed block | After a start, a reset or a reference change (`norm_valid`). |
| Powers or output power not positive | Falls back to 1.0 rather than dividing. |
| A remote client | It runs no engine and has no `div_norm`; it hears the radio's output, which is levelled there. It has no control for it either. |

**Checked.** `test_window`: Sum on Window comes out at 0.00 dB against
arm 0 (+4.20 dB without), Null is untouched (-31.55 dB either way), and
RADE V1 stays at `div_norm` 1.0 with the output unlevelled. The rest of
the suite and both builds are unchanged. SNR is unaffected, as for LC-030
(one multiplier).

**Test aid (LT-027).** A `make DIVCAP=1` build has the "Level output" tick
again, default on, saved, greyed whenever the normaliser is not acting, so
the level can be compared with it off. It exists only in those builds: a
plain build has no tick and always levels, and its object files are
byte-identical to a tree without the aid. It is ours alone (his tree has
the capture hooks, not this) and comes out with DIVCAP at `main`.

**Not measured.** The reason the tick existed, an AGC that reacts to the
level, was not measured on air; if an operator reports the AGC behaving
worse with diversity, this is the first place to look. Nothing here shows
the level held is wanted on RADE V1 either: it is left alone by design.

<a id="lc-058"></a>
## LC-058 — Dead declarations and stale comments found by the 2026-10-14 review

**Kind:** Cleanup. **Files:** `diversity_auto.c`, `diversity_auto.h`.
**Depends on:** nothing. No behaviour changes.

- `diversity_auto_ref_store()` and `diversity_auto_ref_recall()` were
  declared in `diversity_auto.h` with a comment saying the menu calls them
  when the operator changes reference. Nothing defines or calls them since
  `f5a0ce9c` moved the slots into the menu; the declarations and the
  comment go. (The test tools have their own `tool_ref_store()` and
  `tool_ref_recall()` in `test/diversity/ref_slots.h`.)
- The comment on the reference enum said `diversity_auto_restore_state()`
  migrates old props files, "see DIV_REF_SCHEME there". It no longer does
  and the name no longer exists; the sentence goes.
- Three comments named the Resolution control, which LC-053 removed; they
  now say the bin width.

`div_auto_hang` is left alone on purpose: unused, but its field is on the
wire and in the props file (see `DIV_HANG_DEFAULT`).

**Checked.** Plain and `make DIVCAP=1` builds link; `test_props` and
`test_modal` pass after a forced rebuild.

<a id="lc-087"></a>

## LC-087 — The Carrier and CW tracking centre is the dial

**Kind:** Fix. **Files:** `diversity_auto.c`, `diversity_auto.h`, `rx_panadapter.c`.
**Depends on:** nothing. Written on `devtest/everything` (`21ab19c3`, 2026-12-23), brought here 2026-12-29.

With Follow RX Filter ticked, the Carrier reference searched a 400 Hz window
at the middle of the passband, and the CW reference weighted its tone pick
towards the middle. A variable filter cut more on one side moves that middle
but not the carrier or the note. Both now centre on the dial (the pitch in
CW). An edge nearer than 200 Hz narrows the Carrier window; with the dial
outside the passband (SSB with Carrier) the middle is used, as before. The
panadapter overlay and the window seeding use the same function.

**Checked.** `test_cw` 5 (two equal keyed stations under an asymmetric filter;
fails with the old centring) and 6 (window shapes). Not run on the radio.

<a id="lc-088"></a>

## LC-088 — Our engine starts and stops with the objective

**Kind:** Fix. **Files:** `diversity_auto.c`, `radio.h`.
**Depends on:** nothing. The same code is on `feature/diversity-binaural`, 2026-12-29.

The Diversity settings are kept per group of modes, the objective among them.
A mode change (SSB to CW, say), and settings arriving from a client, restarted
the engine only when the objective moved to or from Manual. Since Floor and
NNR came, that is not the whole of it:

- **Floor or NNR to Sum, Null or Best:** the engine stayed off and the weight
  stayed where WDSP's estimator had left it, until something else restarted it
  (Enable, the Mode row, a sample rate change).
- **Sum, Null or Best to Floor or NNR:** the thread stayed up. The receive
  path does not feed it there, so beyond blocks already queued it did nothing.

Choosing a row in the Diversity menu restarts the engine itself and was not
affected. The tests now all use `div_mode_is_engine()`.

**Checked.** `test_modal` 7: every move between the six modes, by mode group
and by settings; 24 of the 72 fail without the fix. Not run on the radio.

<a id="lc-089"></a>

## LC-089 — WDSP: an equaliser point at 0 Hz gives NaN

**Kind:** Fix. **Files:** `wdsp/eq.c` (one expression, in two places, and a comment).
**Depends on:** nothing. Suggested in TAPR/OpenHPSDR-wdsp issue 11, open on 2026-12-29: drop this
when a WDSP release has a fix.

`eq_impulse()` interpolates between neighbouring points, the first being 0 Hz itself. With a point of the
profile also at 0 Hz that segment is zero wide, and 0/0 makes the filter and every output sample NaN. It now takes
the segment's upper point. Every other segment is computed as before.

piHPSDR gets there by itself: `profiles.c` sets no default for the equaliser's second point, for RX or TX, so it is
0 Hz in the default profiles and in props saved from them (the menu shows 10). The Contest and DX profiles
switch the TX equaliser on. The CFC frequencies have the same gap in `profiles.c`, but
`cfcomp.c` already has a guard like this one. It is in WDSP and not in `profiles.c` because it also covers a 0 already saved.

**Checked.** `test/wdsp` (LT-045): RX, TX, and TX with the Contest / DX values, each finite and at the level
it has with the point at 1 Hz; all three fail on the unpatched library. Not run on the radio.

<a id="lc-092"></a>

## LC-092 — WDSP: ANF and ANR diverge when already on at a channel start

**Kind:** Fix. **Files:** `wdsp/anf.c`, `wdsp/anr.c` (one expression and a comment in each).
**Depends on:** nothing. Suggested in TAPR/OpenHPSDR-wdsp issue 12, open on 2027-01-01: drop this
when a WDSP release has a fix.

**When.** In piHPSDR, a start with ANF or ANR saved on and Low Latency (minimum phase) chosen. Not with Linear
Phase, and not when ANF or ANR is switched on while receiving.

**Cause, as the report reads it** (inferred there, not traced). The LMS step is divided by the energy of the delayed
window. A minimum-phase filter's output starts abruptly, so for the first samples that window is at rounding level while the
current sample is at full scale. WDSP 2.2.0's floor of 1e-30 does not bound the step, and one update throws the weights far out.

**Change.** The current sample's energy is added to the normalisation. That bounds the first steps at any signal level, so the
weak-signal behaviour 2.2.0 lowered the floor for stays.

**Checked.** `test/wdsp/test_lms_start` (LT-047): a 1 kHz tone in noise, 2048 taps, 8 s, AGC off. Output over input (3.51 with the filter off):

| Tone | Filter | Low Latency before: loudest block / last second | After | Linear Phase, last second, before / after |
|---|---|---|---|---|
| 0.05 | ANR | 34.3 / 3.81 | 3.54 / 3.39 | 3.39 / 3.39 |
| 0.05 | ANF | 33.1 / 3.26 | 3.11 / 0.51 | 0.50 / 0.51 |
| 1e-6 | ANR | 3.54 / 3.39 | 3.54 / 3.39 | 3.39 / 3.39 |
| 1e-6 | ANF | 2.72 / 0.51 | 3.11 / 0.51 | 0.51 / 0.51 |

Not run on the radio.
