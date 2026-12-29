# Diversity menu: what the engine now expects from it

Notes for dl1ycf, who looks after `diversity_menu.c`. Each item is a
change on our side in `diversity_auto.c` that follows the agreed rule:

> The engine writes a setting only at start-up (props file) or when a
> client takes the server's settings. Any other setting the menu can
> change, the menu owns.

Each item says what the engine does now, what the menu has to do, and
what our `TEST` branch already does in the menu. That way a rewrite of
the menu can carry it over, or do it differently.

Register: [changes.md](../changes.md); the rules are in
[changes/ownership.md](diversity/changes/ownership.md).

---

## E1: RADE V1 that cannot start (LC-031)

**Before.** If `rade_corr_start()` failed, `diversity_auto_start()` set
`div_auto_ref = DIV_REF_DIGITAL_IQ` silently.

**Now.** The reference is left alone and the loop holds; no weight is
produced. **There is nothing for the menu to do**: the RADE V1 status
reads "search". It can't happen at any rate piHPSDR offers, since all of
them are multiples of 8 kHz, so it gets no flag or status of its own.

---

## E2: seeding the window when Follow RX Filter is unticked (LC-032)

**Before.** On untick, the menu called `diversity_auto_seed_window()`,
and that function wrote `div_auto_centre` and `div_auto_width` itself.

**Now.** The engine computes the window and returns it; the menu stores
it:

```c
// diversity_auto.h
extern int diversity_auto_seed_window(double *centre, double *width);
```

- It returns 1 with the window in `*centre` / `*width` when the selected
  reference's window is still at its built-in default (centre 0, default
  width) and the RX filter is at least 20 Hz wide. The window is the
  passband being followed, in the same coordinates as a hand-placed
  window (`div_window_zero()` + centre ± width/2), CW included.
- It returns 0 for "leave the window as it is": RADE V1, a window the
  operator has already placed, or a filter under 20 Hz.

**What the menu needs to do.** In the Follow RX Filter callback, when the
tick goes off:

```c
if (!div_auto_follow_filter) {
  double centre, width;

  if (diversity_auto_seed_window(&centre, &width)) {
    div_auto_centre = centre;
    div_auto_width  = width;
  }

  store_ref_values(div_auto_ref);   // file it under the reference
  div_ref_widgets_show();           // and show it
}
```

Behaviour is unchanged: the same values land in the same globals,
written by the menu instead of the engine.

---

## The antenna readout: ADC1 / ADC2 (LC-034)

Your `890ed310` relabelled the attenuators ADC1 and ADC2. The antenna
line above them still printed the arm index ("ADC0 better by ...",
"using ADC1"). It was also wrong with RX1 set to the second ADC, because
arm 0 is then the ADC RX1 is set to, which is ADC2. Our
`div_arm_status_set()` now does:

```c
const int rxadc = receiver[0]->adc;
...
snprintf(sel, sizeof(sel), "  using ADC%d", (div_auto_arm_pick ^ rxadc) + 1);
...
snprintf(text, sizeof(text), "Antennas  ADC%d better by %4.1f dB%s",
         (((div_auto_arm_db > 0.0) ? 1 : 0) ^ rxadc) + 1, d, sel);
```

Elsewhere, outside the menu, upstream text still says ADC0/ADC1: the
panadapter's overload warnings ("ADC0 overload", "ADC1 overload",
"ADC0+1 overload"), `receiver.c`'s "hard-wired to ADC0", and some
protocol and simulator comments.

---

## Outside the menu: the weights start at 1 + 1j (LC-037)

Not a menu item, but it's your file (`radio.c`), so it goes here. Both
weight pairs are initialised to `cos = 1.0, sin = 1.0`, which is +3 dB
at 45°, while the gain and phase beside them say 0 dB and 0°:

```c
double man_div_sin = 1.0;   // should be 0.0
double auto_div_sin = 1.0;  // should be 0.0
```

**How it happened:**
- **`3d3bb23b` (2019-07-25)** replaced
  `i_rotate[2] = {1.0, 1.0}` / `q_rotate[2] = {0.0, 0.0}` (unity) with
  `div_cos = 1.0` / `div_sin = 1.0`.
- **For seven years it was harmless.** `radio_set_diversity()` calls
  `radio_calc_div_params()`, which recomputes the pair from gain and
  phase, and the props file restores a consistent pair.
- **`4865d602` (2026-09-27)** copied the pair into `man_div_*` and
  `auto_div_*`. The manual pair is still masked. The automatic pair is
  not: nothing recomputes it and it isn't saved. So from start-up until
  the loop's first solve, the combiner applies 1 + 1j while the
  automatic readout shows 0 dB / 0°.
- **Effect: a degraded starting weight, no more.** The first solve
  replaces it within seconds on Window, Carrier and FSK/Digital. On
  RADE V1 it stands until the first lock but can't delay it, since the
  correlator works on the raw arms. It's small in practice; worth fixing
  because it's plainly wrong and the fix is two characters.

**Fix:** `sin = 0.0` on both lines. That's our LC-037, which applies to
your `TEST` as it stands.

---

## Still to discuss (no code yet)

These are in the review table in [changes/ownership.md](diversity/changes/ownership.md) (E3 to E5) and need a
decision from both sides before anyone writes code:

- **E3: live copy versus per-reference slots.** The window and Min
  coherence are each kept twice: once as the live value, and once in a
  slot per reference. The menu stores and recalls them by copying, and
  the engine also sets the live Min coherence from the slot (LC-026). We
  propose that the engine reads the selected reference's slot directly,
  and the live copies go away.
- **E4: Hold.** `diversity_auto_set_hold()` writes `div_auto_hold`. We
  propose that the caller writes it and calls an engine function that
  only does the weight handover.
- **E5: per-mode settings into `profiles.c`.** This is your rule 4.
  Decided: diversity takes the profile grouping from
  `profiles_copy_rxtxprofile()`. DSB moves to the SSB group, and AM, SAM
  and FMN each get settings of their own. Old per-group props keys
  migrate once.

---

## The Restart averaging button is gone (LC-039)

We removed the "Restart averaging" button and its `reset_cb()` from
`diversity_menu.c`. Averaging forgets by itself, and a reference or
follow change already restarts the estimate, so a hand reset is not
needed. Hold and Invert then move up one row each into the freed cell
(LC-040, our own layout, not for upstream), so Hold is at row 3,
column 8. The engine is untouched: `diversity_auto_reset()` and
`DIV_ACTION_RESET` remain.

---

## The second attenuator slider's label (LC-047)

The right-hand attenuator slider is the ADC RX1 is *not* on, but its label
was the fixed text "ADC2:". With RX1 on ADC2 it is ADC1's slider. We
build the label from the same `otheradc` the slider uses:

```c
char otherlbl[16];
snprintf(otherlbl, sizeof(otherlbl), "ADC%d:", otheradc + 1);
lbl = gtk_label_new(otherlbl);
```

The left slider's "RX1 ATT:" is already right.

---

## Averaging to 6 s and an automatic bin width (LC-050 to LC-053; test branch)

On branch `test/auto-bins`, not in `TEST` yet. Changes in
`diversity_menu.c`, for your information:

- **Averaging stops at 6 s.** `DIV_TAU_MAX` 30 → 6 and its comment. Over 70
  captures nothing measured gains from more (T-019).
- **The Resolution control is gone (LC-051 to LC-053).** The engine picks
  the bin width from the reference and the Averaging time
  (`diversity_auto_bin_policy()`) and never writes the setting;
  `div_auto_resolution` holds `DIV_RES_AUTO` (−1), pinned in
  `div_settings_validate()` and `div_settings_load()`. The menu loses the
  label, the combo and `res_changed_cb()`; the grid row stays empty.
  `tau_cb()` calls `diversity_auto_retarget()` after setting
  `div_auto_tau`, so the transform is rebuilt only if Auto's width
  changed. A reference change already restarts the engine. 3 Hz loses at
  every averaging time (T-020); the achieved width is in the status line.

- **The status line shows the coherence (LC-054).** The first status line
  is now five labels side by side (`status_col[]`, `div_status_label()`),
  each left-justified with a minimum width in pixels
  (`DIV_STATUS_W_*`), in the dialog's own font; a "coh  62%" column is
  added for every reference except RADE V1 and `div_status_set()` gains a
  `coh` argument. The old single label's fields moved with the digits.
  `DIV_STATUS_CHARS` is removed.

---

## The client's two adopters are in diversity_auto.c (LC-056)

You asked (2026-10-14) for `diversity_client_set_settings()` and
`diversity_client_set_status()` to move out of `diversity_menu.c`. Done in
LC-056, a pure move:

- Both bodies are in `diversity_auto.c`, after `diversity_auto_apply_status()`.
  Their declarations were already in `diversity_auto.h`, and `client_thread.c`
  needs no change.
- `diversity_auto.c` now includes `client_server.h` and `rx_panadapter.h`;
  `diversity_menu.c` drops `rx_panadapter.h` (it was used only by the status
  adopter).
- **Settled 2026-10-15:** you took this with the repaint in
  `diversity_client_set_status()` removed (a panadapter redraw has to wait for
  complete pixel samples, on the radio and on a client). We have taken your
  form, so `rx_panadapter.h` is no longer included there either and our test
  stubs for `rx_panadapter_update()` are gone. One consequence, not measured:
  a client that gets no further spectrum packet after diversity goes off shows
  the last frame, overlay included, until one arrives.
- Dropped from the text: the commented-out `//div_populate_from_settings();`
  and "and show them" in the first comment.
- Our test programs, which link `diversity_auto.c` on their own, had a stub
  for `rx_panadapter_update()` (gone since 2026-10-15). Nothing else in the tree is affected.

**What the menu does on this path: nothing.** An open menu is not repainted
when a settings block arrives (`diversity_menu_refresh()` went with
`f5a0ce9c`). That was already so; the move does not change it.

Two things about the reasoning that we found while reading the code, in case
they matter for how you want the protocol to end up:

1. **Settings are also sent from the radio during operation.**
   `div_send_settings()` in `diversity_menu.c` has an `else` branch: if the
   radio has a client connected (`remoteclient.running`), moving a control on
   the radio's own panel sends the whole settings block to the client. So the
   client adopts settings during operation as well as on connect. If the
   intent is "radio to client on connect only", that branch is the part to
   remove; we have not touched it.
2. **The radio drops what a client sends.** The client's menu sends
   `CMD_DIV_SETTINGS` (`div_send_settings()` with `radio_is_remote`), but the
   case is no longer handled in `server_command()`; the radio logs a
   forgotten case. So client-to-server settings, which the premise relies on
   for normal operation, do not arrive today. (Recorded on our side as a
   deferred client/server fault in `docs/changes/open-items.md`; we are not
   fixing it unless you want it.)

Neither is needed for the move. They are here because they decide what the
two functions are for.

---

## The Enable tick follows DIVT (LC-057)

With the menu open, switching diversity by the `DIVT` action (CAT, toolbar)
or from a remote client left the Enable check button as it was until the
dialog was reopened: `radio_set_diversity()` changes the engine and does not
know about the dialog.

Fixed in `diversity_menu.c` the way Hold already is: the button is kept in
a static `enable_b` (cleared in `cleanup()`), and `status_update_cb()`
compares it with `diversity_enabled` and sets it when they differ, with
`enable_cb` blocked so it does not call `radio_set_diversity()` again. The
check is next to Hold's and before the early return for "loop not running",
because `DIVT` starts from exactly that state. It follows within one tick
(250 ms). No call from `radio.c` into the menu was added; that is the route
that went with `f5a0ce9c`.

---

## The objective and reference lists are in enum order (LC-059, LC-060)

Two small changes, one request (the objectives read Manual, Sum, Null, Best),
for you to take or not. They touch `radio.h`, `diversity_auto.h`,
`diversity_auto.c` (one line) and `diversity_menu.c`.

- **LC-059.** `DIV_AUTO_*` in `radio.h` is Manual (0), Sum, Null, Best. The
  four `append_text` lines in the objective combo are in the same order. The
  combo already used the enum value as its row, so nothing is mapped.
- **LC-060.** `DIV_REF_*` in `diversity_auto.h` is Window (0), CW, FSK/Digital,
  Carrier, RADE V1, which is the order the "Measure on" list already showed.
  That removes `div_ref_rows[]`, `div_ref_to_row()` and `div_row_to_ref()`: a
  label array indexed by the enum fills the combo and a row is a reference.
  `ref_changed_cb()` keeps a guard for "no row selected".
- **The one line in the engine:** `div_settings_validate()` checked
  `s->ref > DIV_REF_CW`, written when CW was the last value. It is
  `DIV_REF_RADE_V1` now. Anyone reordering the enum again has to move that
  check, which is why the comment in the header says the last enumerator is the
  one it names.

**What changes for stored data.** Sum and Null swap numbers (1 and 2), and
four reference numbers move (Carrier 1 to 3, RADE V1 2 to 4, FSK/Digital 3 to
2, CW 4 to 1). We did not migrate: a props file written before this loads
with those read the other way until it is reset, and we accept that on TEST.
You may want the same, or a marker key; it is your file format.

**The question that is yours.** `CLIENT_SERVER_VERSION` is unchanged, so a
radio and a client built on either side of this change swap Null and Sum and
move four references without either noticing. If you take the change, bumping
`CLIENT_SERVER_VERSION` makes a mismatched pair refuse to connect instead. Update
2026-10-19: LC-063 does bump it, with the layout settled at the same time
(see below).

Not checked on screen: each row of both lists against the objective or
reference it starts, and the Invert button's Null/Sum swap.

---

## The diversity settings command: layout fixed, one version bump (LC-063)

Your warning is right: `band/carrier/digital/cw_cohmin` and `cw_centre/cw_width` were
read by `diversity_auto_apply_settings()` but not in `DIV_SETTINGS_COMMAND`, so
the client's `DIV_SETTINGS` held stack garbage there. We took the chance to fix
the whole layout once. **Nothing here implements client/server**; it is the
struct, its pack and unpack, and the version.

What changed (LC-062 first, LC-063 on it):

- Weighting, Hang, the bin-width setting and RADE V1's threshold are gone from
  the settings block, the engine, the props file and the wire. None had a
  control and each was pinned already (LC-062).
- The command is now (64-bit first, as the header comment asks): `tau, centre,
  width, coherence_min`; three parallel tables `ref_cohmin[8]`, `ref_centre[8]`,
  `ref_width[8]` indexed by `DIV_REF_*`; then `mode, ref, follow_filter, hold`
  and `spare[4]`. 244 bytes, with a `_Static_assert`. A new correlator takes the
  next reference slot; RADE V1 has none.
- `diversity_settings_slot()` is the one place that says which fields are a
  reference's; the sender and the receiver both use it.
- The sender zeroes the command; the receiver starts from the settings in
  force and runs `div_settings_validate()` like a props file.
- `CLIENT_SERVER_VERSION` is `0x01310002`: one bump for this layout, LC-059's
  and LC-060's renumbering and LC-062's removals. Choose the number you like.

Two points for you. **`spare[4]`**: your file has no reserved fields; features
with values (an auto attenuator, an ear split) would get their own command, and
only flags or enums would use a spare byte. Drop `spare` if you prefer. **The
alternative we did not take:** the live `centre`, `width` and `coherence_min`
are redundant with the slot of the selected reference (our E3 above), so they
could leave the wire (24 bytes) and be derived on both ends; that changes the
menu's store and recall, so it is your call. Also flagged: `div_auto_mode` is
sent in both `DIVERSITY_COMMAND` and `DIV_SETTINGS.mode`.

