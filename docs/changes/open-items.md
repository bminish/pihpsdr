# Open items

Part of the local-change register: [changes.md](../changes.md).

Outstanding work comes first (as of 2027-01-01), then what is closed. Nothing here is a local change waiting to be written: LC-059 to LC-063 are in `upstream/TEST` (`30b327e2`); what is left is decisions that are the owner's, work to port or measure, and the client/server faults we are not touching yet.

## Outstanding

**Waiting on the owner (Brendan or dl1ycf)**

- [ ] `div_auto_mode` is sent twice (`DIVERSITY_COMMAND` and `DIV_SETTINGS.mode`): one source of truth, his files. Raised in the LC-063 note; his tree still sends it both ways, so it stays flagged.
- [ ] LC-059/LC-060 not checked on screen: each menu row against the running objective and reference.
- [ ] To discuss with dl1ycf, no code yet: E3 (live copy versus per-reference slots), E4 (Hold), E5 (per-mode settings into `profiles.c`). [menu-notes-dl1ycf.md](../menu-notes-dl1ycf.md#still-to-discuss-no-code-yet), [ownership.md](../archive/diversity/changes/ownership.md#review-e1-to-e8).

**To port from `feature/auto-diversity`** (each takes the next free LC)

- [ ] The time-based slew (Finding 48): written as LC-069 (2026-11-03), measured on seven captures, **not listened to**; commit once it has been.
- [ ] The 0.5 s default averaging.
- [ ] The Carrier tooltip.

**To measure or build**

- [ ] The noise floor (LC-025 on): Best's CW SNR from the floor; `DIV_CW_MIN_BINS`; captures at 48 and 1536 kHz; the attenuator calibration ([noise-floor-refactor.md](../archive/diversity/noise-floor-refactor.md), [feature-att-calibration.md](../archive/diversity/feature-att-calibration.md)).
- [ ] CW, on marginal captures: whether the LC-012 floor binds (it does on strong ones, by 0.07 dB); re-sweep LC-019's 0.2 s.
- [ ] LC-013 (notches): a capture with a steady interferer inside a weaker station's passband. None so far; the mechanism is confirmed on air only.
- [ ] LC-090 (V2 weight phase, one sign) goes with the RADE V2 series: to `TEST` and dl1ycf folded into LC-072, to `devel/wdsp220` if V2 goes there, to `devtest/everything` and `devtest/Joker` by merge. None of `TEST`, `devel/wdsp220` or upstream has the file today, so there is nothing to send dl1ycf yet.
- [ ] rade_c's long-echo sync fix (LT-049) is built in from a patch of ours and has not been on air from this branch. Drop `tools/rade/patches/` and its lines in `build_rade.sh` when upstream rade_c has it.
- [ ] LC-091 (the RADE window's side with our engine off), LC-092 (ANF/ANR at a channel start) and the Floor/NNR passband fix are on all our branches since 2027-01-02; they still have to go to dl1ycf, and none has been run on the radio.
- [ ] RADE V2 (LC-071 to LC-074, on `feature/rade-native`, not `TEST`): built; **the operator's on-air evaluation is the next step**, then cutting the series for `TEST`. What it needs and what is open:
  - A/B on one station and band, V2 reference against Window and FSK/Digital, with a capture (`make DIVCAP=1`) of each run and the RADE engine's log from the same time; what to watch is in [diversity-radeV2-cp.md](../diversity-radeV2-cp.md#9-logging-and-on-air-evaluation). Decode scoring is deferred on purpose.
  - Sum applies the noise-weighted (maximal-ratio) weight since LC-075 (2026-10-29): it was at or above the unit weight on 5 of 5 captures on 40 m (T-027) and on both 60 m captures with it live (T-028). Open under it: the noise estimate on multipath and with a tone in band, the value of a null on V2 (right gain `1/|h1/h0|`), and a second A/B on another day.
  - 80 m, marginal (T-029): the live weight was above the better arm on all three captures of that evening, and Window 0.074 below it on the weakest. The starting weight 1 + 0j is the worst case when the arms are in antiphase (about 150 to 160 degrees on this installation): replayed from cold it scored 0.37 to 0.58 against arms at 0.8 to 0.9, while the weight the engine was holding was within 4 degrees of the one the tracker found at its lock. Supports holding across retunes and attenuator steps; a cold start is not fixed by it.
  - Start weight, measured (T-030, 2026-10-29): over the first 15 s of ten V2 captures, equal gain 0.815, arm 0 alone 0.816, **Window until the lock 0.875**, ceiling 0.903; weights from a relaxed lock reach 0.875 too but fire on 67 of 147 non-V2 captures (CW-lower 4 of 23, USB 16 of 33). Candidate: Window's weight until the prefix locks (run the band solve alongside, or a lag-0 estimate in the V2 module). Not built; **parked until more captures** (what to capture: diversity-radeV2-cp.md, 12.12); no false-lock exposure. RX1-is-better is true of seven captures in ten over the minute (five over the first 15 s), clearly false in three.
  - The weight before the lock is plain 1 + 0j: on an 80 m signal at -7 dB the engine never locked in a minute and summed a dead arm into arm 0 (T-028). A matter for the lock rule: the loosest rule locked at 38 s there. False locks on CW, SSB and a tune carrier are to be avoided, on AM broadcast they are not a concern (owner, 2026-10-29), so the 13 non-V2 locks of the loosest rule (diversity-radeV2-cp.md, 5.4) need re-reading by class first.
  - `cp_replay`'s self-check against the engine's recorded state is clean on locked captures (1 block in 703) and not on `152724` (667 in 703), where the engine never locked: the unlocked search state differs. Unexplained.
  - Invert and Null are 180 degree steps; the value of a null on V2 is uncertain.
  - The lock rule misses 3 weak captures and locks on 2 AM-broadcast recordings; time to lock is 17 to 23 s on the weak ones.
  - Not measured: detection with a strong tone inside a V2 signal, real EMC, the Pi's CPU, the V2 menu row and overlay on screen, the log lines' text.
  - Auto-detecting V1 against V2: Stage 0 is done (the prefix detectors do not cross-lock; the V1 pilot locks late on 2 of 23 V2 captures; 3 of 102 non-RADE captures lock for the V1 pilot or V2 prefix); switching is untested. Plan and results in [diversity-rade-auto.md](../diversity-rade-auto.md). Stage 1 comes after the on-air V2 evaluation.
- [ ] Ear split with Link AGC on: an occasional slow key-down (found 2027-01-01, transmit review of the RADE V2 dual decoder). Normally 20 to 50 ms; 5 of about 370 keyings took 110 to 140 ms against `hpsdrsim` (Protocol 2), so the over starts about 0.1 s late. None in about 100 keyings in Single or about 150 with Link AGC off. Seen with RADE off too (1 in 250), so it belongs to the split, not to RADE; RADE in Dual or Both now has the split up and can meet it. The transmitted signal is not affected. Cause not found; suspected: one of the two linked channels misses its flush and `wait_turnoff()` (`wdsp/channel.c`) runs into its 100 ms timeout.
- [ ] LC-095 (V2 decoder restarted when the ear split goes up or down) to be tried on the radio: change between Dual and Single on a steady signal; the speech should be back within about a second.
- [ ] librade's V2 frame sync takes up to 26 s to notice that it is on the wrong half of the symbol pair: written up with measurements and a proposed change for rade_c in [librade-frame-sync.md](../rade/librade-frame-sync.md). To be taken to rade_c; nothing changed there.
- [ ] RADE V2 Dual on a threshold signal when antenna 2 is 4 to 9 dB worse (found 2027-01-01, 160 m): the lost sync is mostly cured by rade_c `91c1ca1` (98 > 124 s decoded, Single 135 s), but what it decodes is still less clear than Single. For training; until then Single is the better choice there. [rade/paths.md](../rade/paths.md#open)
- [ ] To take in later: the recording with a change of transmit antenna, `20270101-225553` ([rade/paths.md](../rade/paths.md#candidate-for-later-a-change-of-transmit-antenna)).
- [ ] RADE V2 Dual after Run 3 (2027-01-02; the same with seed 202, now built in): a little better than Run 2B, still behind Single in simulation on long echoes at good SNR and with a weak, much poorer second antenna. Find the cause before another run, and score on captures of another day. [rade/paths.md](../rade/paths.md#open)
- [ ] RADE V2 Dual or Both with duplex on Protocol 2 (2027-01-01, from reading the code, **not tested**): receive is expected to be silent while transmitting, because only RX1 is fed then and the paired feeding waits for RX2. Single is not affected.
- [ ] Open from the 24 Hz tier (T-019/T-020): Carrier (six AM captures only), fast fades, Null against a real interferer, 96, 384 and 768 kHz, finer bins for narrow-tone digital modes.
- [ ] Pi: run the functional suite on the CM5 (needs `libopus-dev`, now in the bundle's check).
- [ ] Pi, only if wanted: vectorise RADE V1's decimator (3.0x faster, 0.7 % of a core at 192 kHz); FFTW wisdom for dl1ycf.
- [ ] LC-061's two seeds are chosen by what the modes carry, not by a sweep; a capture set per mode would back or change them.

**Carried from the old `devtest/everything` (2026-11-21 to 11-23)**

- [ ] Old (FIFO) side tone path clicks when the PipeWire graph is forced to 1024 frames ([cw_sidetone-findings.md](../cw_sidetone-findings.md)): whether to size the FIFO from `n_frames`.
- [ ] RADE V2 against David Rowe's test report ([rade/v2-test-report-review.md](../rade/v2-test-report-review.md), 2026-11-23): sensitivity, PAPR, acquisition and EOO match; nothing changed. Proposals awaiting decision, in order: (1) latency - measure RX end to end, then `dsp_size` 512, a one-frame V2 prefill, a smaller V2 cushion; (2) V2 defined level 0.504 -> about 0.60 (+1.5 dB, per air-run-2 and the report); (3) PAPR at the PA output with and without PureSignal; (4) `agc_ab.py` for V2; (5) official verification with radae `loss.py` (radae not installed here); (6) log `rade_clock_offset_ppm()`.

**Client/server: tracked, not fixed (decided 2026-10-01; take upstream there)**

- [ ] The radio ignores a client's auto-diversity settings; LC-003 (client settings block starts from the settings in force) is now done in the receiver by LC-063, but its menu half and LC-004 (a client's Min coherence move) stay deferred; no menu refresh from a settings block. Detail below.

**Flagged for dl1ycf, not changed here**

- [ ] Upstream text that still says ADC0/ADC1. List below.
- [ ] A mode change with the Diversity menu open does not refresh it (cured by E5).

## Closed

- [x] LC-059 and LC-060, the objective and reference order (2026-10-15); LC-061, the fresh-install seeds (2026-10-15). Decisions: no props migration, capture format 5; the wire bump is now LC-063.
- [x] LC-062, Weighting, Hang, the bin-width setting and RADE V1's threshold removed (2026-10-19); LC-063, the settings command's layout and the version bump (2026-10-19). LC-059 to LC-063 accepted into `upstream/TEST` (`30b327e2`, 2026-10-27), the layout and `CLIENT_SERVER_VERSION` `0x01310002` as we wrote them.
- [x] Bin width, Auto only: done in LC-062 (the setting, props key and wire field are gone).
- [x] LC-048 to LC-058 accepted into `upstream/TEST` (`07ae1f56`); the leftovers in `diversity_auto.h` were LC-058.
- [x] The empty-band stand-down: decided against (2026-10-14, T-026, settled decision 5).
- [x] The 24/12/6 Hz Resolution menu: ported as LC-051, replaced by Auto (LC-052, LC-053).
- [x] Pi 5 rerun (2026-10-08): no regression, no dropped blocks, no bottleneck; worst row RADE V1 on one sideband at 1536 kHz, 13 % of one core of four ([findings](../archive/diversity/bench/pi5-rerun-20261008.md)). No code change.
- [x] The noise floor's selection (LC-033).
- [x] E1 (LC-031) and E2 (LC-032) of the ownership review.
- [x] Not carried, by decision: the 6 Hz default bins. We keep upstream's 12 Hz; the Averaging slider is the control an operator uses most, and 6 Hz doubles the FFT length and block duration.
- [x] `TEST` resynced onto `upstream/TEST` `30b327e2` (2026-10-30): LC-059 to LC-063 accepted, rebuilt from the non-LC commits; force-pushed to `origin/TEST` with the owner's OK (`c669e307` to `80a75fed`).
- [x] `TEST` resynced onto `upstream/TEST` `b0b1d4e9` (2026-10-19): three of his commits (client discovery host entry, `wdsp` header tidy), no conflict; force-pushed to `origin` with the owner's OK.

## Detail on the outstanding items

## Client/server: tracked, not fixed

Decided 2026-10-01: at this stage we do not work on the client/server
model. Faults in it are recorded here and fixed later; where upstream
changes it, we take upstream.

- **The radio ignores a client's auto-diversity settings.** `f5a0ce9c`
  put the radio-side `CMD_DIV_SETTINGS` case in `server_command()` under
  `#if 0`, with a comment that the server only sends such data on
  connect. But the client's menu still sends it (`div_send_settings()`
  when `radio_is_remote`), and the radio now logs "forgotten case" and
  drops it. Radio-to-client is handled in `client_thread.c` and is not
  affected. Worth telling dl1ycf.
- **The client fills its settings block from the wire only.**
  `diversity_client_set_settings()` (in `diversity_auto.c` since LC-056) leaves the per-reference slots
  uninitialised, so a reference change on the client recalls garbage.
  That was LC-003's client half (deferred).
- **A client's Min coherence move would be dropped** if the handler came
  back: the wire carries only the live value, and LC-026 takes the slot.
  That was LC-004 (deferred).
- `diversity_menu_refresh()` and `div_populate_from_settings()` are gone
  upstream; nothing updates an open menu from a settings block.

## Objective and reference order: what is still open after LC-059, LC-060 and LC-063

Both enums were reordered to the menu order (done 2026-10-15). Still open, and his:

- `CLIENT_SERVER_VERSION` is bumped by LC-063, so a mismatched pair now
  refuses instead of silently swapping Null and Sum.
- A props file written before the change loads with Null and Sum, and four
  references, read the other way until reset (`reset_diversity_props.py`).
- Not checked on screen: each row against the running objective and
  reference.

## Flagged for a later patch

- **LC-041 to LC-043 have no `Local-Change:` trailers, and LC-041's commit
  holds a second change.** Registered 2026-10-05 after the commits were
  pushed to `test/binaural-agc-link`. Reword them at the next rebase:
  `92dd3bf5`, `2dd0e077`, `e798f1d1` (LC-041), `063e30ff` (LC-042),
  `e9630a2a`, `054813d8` (LC-043). (On `feature/diversity-binaural` as of
  2026-12-07: `f891b9e4`, `911a30ac`, `e5e996a5`, `7ff7506a`, `5100be66`,
  `4769e547`; LC-077 to LC-081 there have no trailers either.) `e798f1d1` also carries the AGC slider's
  fast path and should be split so that the slider fix is its own LC
  ([lc-engine.md](../archive/diversity/changes/lc-engine.md#lc-041)).

- **Upstream text still says ADC0/ADC1** (for dl1ycf, not changed
  here):
  - `rx_panadapter.c`'s overload warnings ("ADC0 overload", "ADC1
    overload", "ADC0+1 overload");
  - `receiver.c`'s "hard-wired to ADC0" comments;
  - the protocol and simulator comments (`old_protocol.c`,
    `new_protocol.c`, `newhpsdrsim.c`, `hpsdrsim.c`), which already mix
    both conventions;
  - the `ADC0`/`ADC1` overload globals in `radio.c`.

  The receive menu already says ADC1/ADC2.

- **A mode change with the Diversity menu open no longer refreshes it.**
  `f5a0ce9c` removed `g_idle_add(diversity_menu_settings_changed, ...)`
  from `diversity_auto_mode_changed()` and the function itself. The
  engine swaps in the new mode group's settings, but the open menu keeps
  showing the old group's controls, and a moved control then writes the
  displayed (old) value. Rare, since the mode seldom changes with the
  menu open. Taken from upstream for now (decided 2026-10-01). The
  intended cure is E5 in [ownership.md](../archive/diversity/changes/ownership.md#review-e1-to-e8): the per-group settings move
  into `profiles.c`.
- Done: the `f5a0ce9c` leftovers in `diversity_auto.h` (LC-058, in his tree).

## Notes on the work to port and measure

The list is at the top of this file; the evidence behind it:

- The validation scenario for LC-013 (notches): no capture checked so far
  has a steady interferer inside a weaker station's passband. See "What the capture set offers so far" under [LC-013](../archive/diversity/changes/lc-gate.md#lc-013).
- **The noise floor (LC-025 and after): still open** (from
  [noise-floor-refactor.md](../archive/diversity/noise-floor-refactor.md)): Best's CW SNR
  from the floor; `DIV_CW_MIN_BINS`; captures at 48 and 1536 kHz; and the
  attenuator calibration
  ([feature-att-calibration.md](../archive/diversity/feature-att-calibration.md)).
- CW, from porting LC-017 to LC-019:
  - **The LC-012 floor binds on CW.** Three tone bins at CW's averaging
    put it at its 0.5 cap, so it, not the 0.10 setting, is the gate.
    Scored with and without it (a scratch build) over the 16 segments of
    the eleven captures: mean −0.14 dB with it, −0.07 without; without
    it is better on 7 segments and worse on 1. Small, and within the
    scorer's reach on these strong captures, but the direction is
    consistent. Revisit with marginal CW captures.
  - **LC-019's 0.2 s** wants re-sweeping on marginal CW captures.
  - **A strong carrier that appears** is accepted until key detection's
    floor climbs to it (LC-018, Limitation).
  - `score_cw.py` follows AD-50's yardstick but not its scripts, so
    AD-50's figures are not reproduced to the decimal. FSK/Digital
    scores better here than there (−0.14 against −0.42).
  - **A beacon's steady tone is rejected as a carrier** by key detection
    (T-012): the weight is held through it. FSK/Digital, which uses it,
    scores 0.3 dB more on that capture. Only a concern for beacons or
    tuning carriers that are themselves the wanted signal.

## Efficiency on the Pi: closed (rerun done 2026-10-08)

**Rerun result: no regression, no dropped blocks, no bottleneck** (worst
row: RADE V1 on a single sideband at 1536 kHz, 13 % of one core of four).
Write-up: [../bench/pi5-rerun-20261008.md](../archive/diversity/bench/pi5-rerun-20261008.md).
Open from it: the functional suite has still to be run on the Pi (it
needs `libopus-dev`, now in the bundle's check). RADE V1 on an AM passband
is an outlier and stays as it is. What follows is the 2026-10-02 text.

Measured on a CM5 with the LT-020 bundle. The analysis is in
[../bench/pi5-analysis.md](../archive/diversity/bench/pi5-analysis.md). **The Pi 5 coped:**
at 192 kHz and below every reference cost under 1 % of one core, except
RADE V1 (up to about 6 % searching on an SSB passband). That analysis also
quoted RADE V1 on an AM passband (9 %, 15 % at 1536 kHz); that is a real
outlier (the search follows the passband, one bank unless it straddles the
carrier), so it is withdrawn and not scored. No code change (decided
2026-10-08). The engine changed afterwards (Auto bin width, always-on
Level output); the 2026-10-08 rerun covers that and found no regression.
What is left is headroom, all optional:

- **Candidate LC:** vectorise RADE V1's decimator. 3.0× faster on the Pi,
  same output; saves 0.7 % of a core at 192 kHz and 5.5 % at 1536 kHz.
- **For dl1ycf, if at all:** FFTW_MEASURE plans from wisdom built at
  first start (about 2.5 minutes on the Pi, as WDSP's), 35-48 % off the
  FFTs from 8192 points up. Planning MEASURE live takes 17-51 s a size on the Pi, so it can
  only come from wisdom.
- **Not now:** decimating before the FFT (a gain only at 1536 kHz), the
  sorts (negligible), and RADE V1's search (3-5 %; needs `perf` on the
  Pi to go further).
- Done earlier: the noise floor's selection (LC-033).
