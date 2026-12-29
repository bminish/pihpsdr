# History

Part of the local-change register: [changes.md](../changes.md).

Newest first.

- 2026-11-23: **RADE V2 test report reviewed** against our measurements
  ([rade/v2-test-report-review.md](../rade/v2-test-report-review.md)). No
  sensitivity to recover (`loss_check.sh` with librade 23c3746: V2 delta
  0.0000); the report's +44 Hz false sync is fixed by librade 23c3746.
  Proposals listed in open-items, nothing changed.

- 2026-11-21: **`devtest/everything` brought up to date by merging, not rebasing.**
  `origin/TEST` (`a6894cb5`) merged in (`57c87d8e`; the old tip kept as tag
  `backup/devtest-everything-pre-merge-20261121`): the paired AGC on the
  consolidated WDSP taken from `feature/diversity-binaural`'s reconcile, the
  38 old-layout docs the merge re-created dropped in favour of
  `docs/archive/diversity`. Then cherry-picked: from the binaural branch
  LC-079 to LC-081 and its test and docs commits (in `div_split_set()` the
  RADE guard was kept above LC-080's new order); from `feature/rade-native`
  the V2 tuning indicator and LC-076's test stub; the synth-sidetone finding
  on the old path at quantum 1024. librade rebuilt at 23c3746. Builds with
  `RADE_NATIVE=ON`; `test/diversity`, `test/binaural` and `test/rade_native`
  pass (the last needs a fixture, see open-items).

- 2026-11-21: **`TEST` re-synced onto `upstream/TEST` `a6894cb5`** (from
  `60e6f8dd`; 16 upstream commits, none of them ours): the consolidated WDSP
  (`8c915c71`, `9dd93883`, `b71a9fae`: `wdsp.h` exports as `WDSP_API`,
  `linux_port.[ch]` replaced by `wdsp_platform.h`/`wdsp_platform_posix.c`,
  thread naming), PipeWire FL/FR channel layout (`02dcb49c`), unused ADCs to
  maximum attenuation (`fb3c6e7e`, `25e879fe`), the VFO menu overhaul, TCI MOX
  wait, CAT/TCI long-jump fix and the PURESIGNAL Saturn change. Our layer
  replayed unchanged as the one tooling commit (tree identical); backup tag
  `backup/TEST-pre-rebase-20261121`. `feature/synth-sidetone`,
  `feature/rade-native` and `feature/diversity-binaural` were rebased onto it
  the same day (backup tags `backup/<branch>-pre-rebase-20261121`); the
  binaural branch's reconcile with the consolidated WDSP is in its
  `docs/binaural/README.md`. Details:
  [upstream-reconcile.md](../archive/diversity/changes/upstream-reconcile.md#2026-11-21-re-sync-onto-a6894cb5-no-lc-taken).

- 2026-11-03: LC-069, the time-based slew (Finding 48), written on `feature/rade-native` and measured on seven captures
  (at or above the shipped slew in 14 of 14 cells); in the working tree, not committed, not listened to. Two other ideas from
  Linrad's diversity page were tried the same day and dropped: its noise-only residual channel is 1 - coherence to 1e-7, and its
  excess-over-floor bin weighting did not beat plain weighting (a Linrad comparison, no LC).

- 2026-10-30: **branches tidied.** The binaural branch is now `feature/diversity-binaural`
  (was `feature/diversity-binaural-3-rebase`). Archived under `history/diversity/`:
  `binaural-2` (was `feature/diversity-binaural-2`), `auto-diversity`
  (`feature/auto-diversity`), `auto-bins` and `autobins-renum` (`test/auto-bins`),
  `noise-correlator`, `radeV2-correlator`, `radev1-level`, `binaural-agc-link`
  and `pr-menu-ref-row` (`pr/diversity-menu-ref-row`; no PR open). Backup
  branches became tags (`backup/TEST-pre-rebase-20261012`, `-20261019`, `-20261030`,
  `backup/TEST-rebase-20261019`, `backup/binaural-3-pre-rebase-20261030`). The 15
  `history/pipewire/*`, `history/upstream/*` and `history/docs/*` branches are in
  `~/sdr/archive/pihpsdr-history-pipewire-upstream-20261030.bundle` and gone from
  `origin` (restore with `git fetch <bundle> 'refs/heads/*:refs/heads/*'`). Left in
  place: `fix/diversity-flat-weighting-TEST` (PR #149), `fix/p2-unused-adc-bpf-bypass-master`
  (PR #140), `feature/rade-native`.

- 2026-10-30: **the binaural branch rebased onto `TEST`** (`a6bdcb79`), as
  `feature/diversity-binaural-3-rebase`, with `git rebase --onto TEST 229e5581`:
  only the 24 binaural commits after the 5db64949 re-sync were replayed; the
  earlier LC series is already on `TEST`. LC-046 (code and register) was
  skipped as already there. Backup `history/backup/binaural-3-rebase-pre-rebase-20261030`.
  Conflict resolutions: `tci_audio_rx_active` is now per receiver (the split
  feeds stream 0); `div_arm_swapped()` went with LC-022, so Balance ATT takes
  the arm's ADC from `receiver[0]->adc`; the `docs/changes.md` register and
  `history.md` follow `TEST`'s layout. LC-041 to LC-043 are not in `TEST`'s
  register yet (only their write-ups).

- 2026-10-30: upstream took LC-059 to LC-063 in `30b327e2` ("some updates and
  alignment with BMs auto-div version", 2026-10-27), along with changes of his
  own (client start-up threads, `profiles.c` audio keys, `wdsp` alignment).
  `TEST` rebuilt on it: backup `history/backup/TEST-pre-rebase-20261030`, 28
  non-LC commits replayed on `TEST-rebase-20261030`, plus LT-037 for the
  `test_modal` checks that rode in LC-061's commit. The register has no pending
  change; the next number is LC-064. The suite passes. Force-pushed to `origin/TEST` with the owner's OK (`c669e307` to `80a75fed`). Full record:
  [upstream-reconcile.md](../archive/diversity/changes/upstream-reconcile.md#2026-10-30-the-third-reconcile).

- 2026-10-29: RADE V2, the start weight before the lock measured offline (T-030): Window's weight until the prefix locks is the leading
  candidate (0.875 against 0.815 for equal gain, ceiling 0.903); weights from a relaxed lock ruled out (false weights on CW and SSB). Parked,
  with the owner, until more captures; no code. Section 12.12 of the V2 note lists what to capture.
- 2026-10-29: RADE V2, Sum applies the noise-weighted gain (LC-075), on `feature/rade-native`. From the first on-air captures
  (T-027, five 40 m captures: the unit weight lost to one antenna alone on the weakest, the tracker's own logged maximal-ratio
  weight did not), designed (V2 note, section 12), built and checked offline, then confirmed on two 60 m captures
  with it live (T-028). Slew, hold threshold and Averaging left as they were after sweeps. Decided with the owner.
- 2026-10-22: RADE V2 reference (LC-071 to LC-074, LT-038), on
  `feature/rade-native`. V1 reviewed against rade_c first; then a V2 tracker
  from the cyclic prefix, checked against rade_c's own V2 receiver over all
  171 captures, then the engine hook. Decided with the owner: V1 and V2 are
  separate references side by side, auto-detection waits for the on-air
  evaluation, Sum uses the unit co-phase weight for now (the noise-weighted
  weight is logged, not used), the engine's slew does the smoothing, Invert
  and Null are allowed, and decode scoring is deferred in favour of the
  operator's on-air runs. Details: [../diversity-radeV2-cp.md](../diversity-radeV2-cp.md).
- 2026-10-19: LC-062 and LC-063. Prompted by dl1ycf's report of uninitialised
  fields in `diversity_client_set_settings()` and his wish to fix the
  settings command's layout so `CLIENT_SERVER_VERSION` moves once. LC-062
  removes Weighting, Hang, the bin-width setting and RADE V1's threshold
  (all already pinned); LC-063 gives the command its final layout (parallel
  per-reference tables, 8 slots, 4 spare bytes), makes the client start from
  the settings in force and validate, and bumps the version to `0x01310002`
  (one bump for LC-059, LC-060, LC-062 and the layout). Tooling LT-035 and
  LT-036. Decided: keep the live centre/width/coherence_min on the wire and
  flag dropping them (E3) as the alternative.

- 2026-10-19: `TEST` resynced onto `upstream/TEST` `b0b1d4e9` (three commits
  of his: the client discovery "host entry" fix and a `wdsp` header tidy;
  none touches our files). Rebased on `TEST-rebase-20261019`, 25 commits, no
  conflict; backup branch `history/backup/TEST-pre-rebase-20261019`. Force-pushed
  to `origin/TEST` with the owner's OK (`2f6e1f01` to `c08f2a36`, `--force-with-lease`).
  Docs reviewed: the outstanding work is now first in `changes.md` and
  `open-items.md`, and what is done is marked closed.

- 2026-10-15: LC-061, a fresh install seeds AM, SAM and DSB on Carrier and
  the digital modes on FSK/Digital ([lc-settings.md](../archive/diversity/changes/lc-settings.md#lc-061)).
  Local, pushed to `origin/TEST` (`2f6e1f01`).

- 2026-10-09: LT-027, the "Level output" tick put back in `make DIVCAP=1`
  builds only, as a local test aid for comparing with the normaliser off.
  Plain builds are unchanged (objects byte-identical) and always level, as
  LC-055 says.

- 2026-10-08: **history tidied.** The 126 commits on top of `f9803763` (12 of
  them code; the rest docs and tooling, in the order they were written)
  rewritten as 16 logical ones: the eight code changes LC-048 to LC-055, one
  each and source-only (the LC-052 and LC-053 fixups folded in, LC-052's
  message rewritten to the final policy), then four tooling commits (capture
  recorder, test harness, sweeps, Pi 5 bundle), then four docs commits. The
  tree is unchanged apart from this entry. Backup tag
  `backup/TEST-pre-tidy-20261008`. From now on a code change is one commit,
  and the tooling and docs that follow it are folded into the topic's
  commits, not appended one note at a time.

- 2026-10-08: the Pi 5 rerun done on the CM5 (LT-026): no regression, no
  dropped blocks, no bottleneck; findings in
  [../bench/pi5-rerun-20261008.md](../archive/diversity/bench/pi5-rerun-20261008.md). The
  functional suite did not run there (the Pi lacks `libopus-dev`; added to
  the bundle's dependency check). The comparison script's first verdict,
  four "regressions", was all noise (two on code that had not changed, two
  that reversed between the paced and hot runs); it now needs both pacings
  to agree.

- 2026-10-08: the Pi 5 benchmark bundle reworked (LT-026) for a rerun on the
  Pi: transform size from Auto's own policy, the 24 Hz tier, Best, Null,
  notches, start / stop / restart timings, the receive-thread combine, the
  functional suite on the Pi, and a comparison against the 2026-10-02 run.
  RADE V1 on an AM passband dropped (a real outlier: the search follows the passband). The Pi item is
  reopened until the rerun has been done. No Pi figures yet.

- 2026-10-08: LC-055, Level output is always on where it applies: the menu
  tick and the saved setting are removed (owner's decision). The write-up
  lists when it applies and when it does not. The tick had been kept as an
  operator choice because the AGC interacts with it; that interaction is
  not measured.

- 2026-10-08: replayed onto `f9803763` (copyright lines for the owner; our
  Makefile DIVCAP block added to his tree without the module). Tree change
  is exactly his `src/` lines; backup tag
  `backup/TEST-pre-copyright-sync-20261008`. See
  [upstream-reconcile.md](../archive/diversity/changes/upstream-reconcile.md#follow-up-commit-f9803763-2026-10-08).

- 2026-10-08: `test/auto-bins` pulled in (LC-050 to LC-054 here, LC-048 to
  LC-052 on the branch, renumbered because LC-048 and LC-049 were taken
  by the reconcile). See [upstream-reconcile.md](../archive/diversity/changes/upstream-reconcile.md).

- 2026-10-08: **upstream took the series.** `f05546e3` ("Aligned with BM's
  auto diversity repository") is one squashed commit with our source;
  with it came two TCI commits (`b5be5b73`, `6ce76a30`) that are not
  ours. Checked by tree: for the ten files it touches, `git diff
  upstream/TEST TEST` was seven lines, of which one is real (LC-001's
  call placed after `vfo_restore_state()`, taken as his). Every LC is
  therefore Upstream. `TEST` rebuilt on `upstream/TEST` by replaying the
  78 tooling and docs commits, not the 47 LC commits; backup tag
  `backup/TEST-pre-rebase-20261008`. LC-048 added (two stale comments) and LC-049 (the reference-only code cut). DIVCAP kept whole until `main`; PR #150 closed.
  Record, with the open decisions: [upstream-reconcile.md](../archive/diversity/changes/upstream-reconcile.md).
- 2026-10-08: T-022, captures with interferers (local noise on the MW band,
  an EMC source nulled by a window offset, an AM station beside another, at
  96, 192 and 768 kHz). On a stationary interferer Null depth does not depend
  on the bin width or on Averaging, so Auto costs nothing there; Carrier
  Sum wants 24 Hz at every averaging time (candidate, not adopted). The
  captures stopping when Averaging crossed 1 s was Auto restarting the
  engine; the recorder now holds the transform while it records (LC-052
  fixup). LT-025.
- 2026-10-12: T-023, the 6145 kHz PV inverter noise (two captures, ADC1
  antenna changed between them). A 100.1 Hz burst train with no spectral
  comb; the burst-on minus burst-off covariance gives a weight that wanted
  CW, SSB, AM and FSK do not disturb. Analysis only, no engine change.
- 2026-10-14: `TEST` rebased onto `upstream/TEST` (five commits of his, backup
  tag `backup/TEST-pre-rebase-20261014`) and force-pushed. His "Small
  alignments with master" removed the DIVCAP block from the Makefile, so
  `make DIVCAP=1` built a plain binary; restored (LT-029). LC-056: at his
  request the client's two `g_idle_add` adopters move from `diversity_menu.c`
  to `diversity_auto.c` (stubs: LT-030).
- 2026-10-14: T-026, the empty-band stand-down against today's engine: not needed
  (Level output and LC-012 already cover it: 18 of 27 captures within 0.5 dB
  of arm 0, four more below it), costs a timer, and assumes arm 0 is the good antenna. Decided
  against; settled decision 5; off the to-port lists.
- 2026-10-14: LC-057, the Enable tick follows `DIVT` (and a remote client) while
  the Diversity menu is open: the status tick syncs it, as it does Hold.

- 2026-10-07: branch `test/auto-bins` from `TEST`: T-019 and T-020 (the
  Averaging time and the bin width, swept over the capture set), LC-050
  (the slider stops at 6 s), LC-051 (Resolution 24 / 12 / 6 Hz, 3 Hz
  retired) and LC-052 (Auto bin width from Averaging), with LT-022 and
  LT-023. Then LC-053: Auto made the only bin width, the Resolution
  control removed, the stored value pinned like Hang. Then LC-054: the
  status line shows the coherence on Carrier, CW and FSK/Digital as well
  as Window. T-021 tested Auto's thresholds against fixed 12 Hz and the
  policy changed: 24 Hz up to 1 s on Window, Carrier and FSK/Digital, no
  6 Hz tier. Twelve captures taken afterwards (15 m and 20 m SSB, FSK,
  PSK31, a multitone mode, a digital signal near 14092 kHz) confirmed
  Window and sank 24 Hz on FSK/Digital (PSK31 and the multitone mode lost
  1.4 to 4.4 dB on Sum): FSK/Digital is now at 12 Hz. Accepted: the
  automatic choice is a fraction of a dB from the best on average (mean
  0.2 to 0.4 dB, tail to 2 to 7 dB on single captures), in return for no
  control to set wrongly. For testing; `TEST` is unchanged.

- 2026-10-07: LC-047, the second attenuator slider is labelled with its
  own ADC; it said "ADC2:" when RX1 was on ADC2 (the one flagged for
  dl1ycf at the 2026-10-05 re-sync, now fixed locally).

- 2026-10-07: **LC-022 dropped.** Its only code left after `5db64949` was
  a context field that restarted the statistics when RX1's ADC moved, plus
  `div_arm_swapped()`. The restart was not worth a change (the move is
  rare, the averages turn over in seconds), and LC-034 and LC-044 only
  needed "is this ADC RX1's?", which is `receiver[0]->adc`. Both rewritten
  to use it, so neither depends on anything; LT-011's capture flag likewise,
  and it no longer marks a context change (`test_capture` now expects one
  step and one reset, not two). Prompted by dl1ycf's remark that the ADC
  number does not say which IQ pair a thing belongs to (his warning about
  `diversity_auto_att_changed()` is the bug LC-044 fixes). Rebased on
  `TEST-rebase-20261007`; backup tag `backup/TEST-pre-rebase-20261007`.
  The ADC1/ADC2 labels in the UI stay as they are.

- 2026-10-06: **re-synced onto `c60db7b4`** ("Corrections to TCI audio",
  `tci.c` and `tci_audio.c` only), by rebase, no conflicts; backup tag
  `backup/TEST-pre-rebase-20261006`. The register and its write-ups were
  then audited against the code. Corrected: LC-046's dependencies (it
  does not apply to bare `upstream/TEST`: it needs LC-002's width
  constants, LC-009's seed function and LC-017's CW width) and its
  "not in the suite" note (`test_window`'s Carrier-follow check covers it
  and passes); the Carrier follow known gap (that check now counts; the
  line stays for `test_props`' scheme-3 migration only); LC-035's file
  list (no `receiver.c`); the menu-side list in `ownership.md`.

- 2026-10-06: LC-046, the Carrier reference follows the RX filter when
  Follow is ticked (400 Hz mid-passband); it had always searched the hand
  window. Confirmed in use.

- 2026-10-05: LC-045, the Min coherence slider's bottom no longer follows
  the occupied span on FSK/Digital (it jumped; LC-012's floor, found in
  use on the rebased build, not caused by the re-sync). Confirmed cured
  in use. The same day: the trailers of LC-031 to LC-037 and the tooling
  commits that shared the fault (15 commits) reworded so git parses
  them, and the stale "arms are exchanged" comment on `div_auto_arm_db`
  fixed in LC-035 rather than LC-044. LC-022's unlisted dependency found:
  LC-013 (textual). The series pushed to `origin/TEST` after the owner's OK.
- 2026-10-05: **re-synced onto `5db64949`** (dl1ycf's "ADC2 for RX1 as
  the primary receiver"), by rebase; backup tag
  `backup/TEST-pre-rebase-20261005`. One real conflict, in LC-035's
  comments (upstream removed `indep_att`). Upstream's commit took the
  routing half of LC-022: DDC0 is RX1's ADC, so our exchange in
  `rx_add_div_iq_samples()` and the protocols would have swapped twice.
  LC-022 is reduced to the context restart; LC-034 stands. LC-044 added:
  `diversity_auto_att_changed()` took ADC index 1 for arm 1. Upstream's
  removal of `radio_div_auto_owns_weight()` taken, logged in open-items.
  Also in `5db64949`: `indep_att` removed from the wire
  (`CLIENT_SERVER_VERSION` 0x01310001), sliders indexed by ADC, the menu's
  ATT row now "RX1 ATT" / "ADC2" (which names the wrong converter when
  RX1 is on ADC2; for dl1ycf). `upstream/master` is 72 commits ahead of
  TEST (the 3.1 update, `Test-3.1`) and rewrites most of our files: the
  next resync that brings it in will be large.

- 2026-10-03: **branches tidied.** Branches that were finished,
  contained elsewhere or idle were removed or moved under `history/`;
  pre-rebase backups became tags. Nothing was lost: each old name below
  maps to where its commits now are. `docs/TCI_PROTOCOL.md` (a
  reference for the TCI server, 2026-07-08) was on the local `master`
  only; it is now here and on `history/docs/tci-protocol`.

  | Old name | Now |
  |---|---|
  | `history/backup/<name>` (7 branches) | tag `backup/<name>` |
  | `wip/lc-025-noise-floor` | `history/diversity/noise-floor-wip` |
  | `fix/p2-unused-adc-bpf-bypass-TEST` | `history/upstream/p2-unused-adc-bpf-bypass-TEST` |
  | `test/noise-floor` | tag `noise-floor-eval-20261001` (same commit) |
  | `test/diversity-arm-swap` | contained in `history/diversity/binaural`; on `TEST` as LC-022 |
  | `test/best-floor-bias`, `test/quickselect`, `port/noise-floor`, `resync/TEST-890ed310`, `TEST-rebase-20261001` | on `TEST` (removed) |
  | `feature/parallel-rx-shutdown` (PR #139, closed 2026-10-03: superseded by upstream `49892a0b`) | `history/upstream/parallel-rx-shutdown` |
  | `master` (local) | reset to `origin/master`; its one commit is `history/docs/tci-protocol` |

- 2026-10-02: the Pi CPU item closed. LT-020 (the Pi 5 bundle) run on a
  CM5; analysis in `docs/archive/diversity/bench/pi5-analysis.md`. The Pi copes with
  every reference at every rate. Candidates ranked: RADE V1's decimator
  (3× by vectorising), MEASURE plans from wisdom, and not decimating
  before the FFT.
- 2026-10-03: LC-039, the Restart averaging button removed from the
  Diversity menu (a UI removal in dl1ycf's file; tracked, written up for him).
- 2026-10-04: LC-040, Hold and Invert move up one row each into the cell the
  Restart button left (our own layout change; not for upstream).
- 2026-10-02: the register split into a short index (`changes.md`) and
  per-topic files under `docs/changes/`. LC-037's write-up corrected: it
  overstated the effect. The starting weight cannot delay a RADE lock
  (the correlator works on the raw arms), and a non-optimal start costs
  little on a fading HF channel. Found while splitting: LC-031 to LC-037
  carry trailers git cannot parse (flagged in open-items).
- 2026-10-02: LC-038, the RADE V1 overlay covers the outer carriers
  whole; confirmed on air.
- 2026-10-02: LC-037, the weights start at unity (`radio.c`, a 2019
  slip unmasked by the 2026 manual/auto split); written up for dl1ycf.
- 2026-10-02: LC-036 (with its naming fixup) and LT-019 brought into
  `TEST` from `test/best-floor-bias` by fast-forward.
- 2026-10-02: LC-036 and LT-019 on `test/best-floor-bias` (Best's
  percentile-floor bias, and the one-arm-clear rule).
- 2026-10-02: the findings' "What is still open" evaluated against
  `TEST`; two new issues flagged (Best's percentile floor, the 1 + 1j
  start weight); five feature-only changes listed under Pending.
- 2026-10-02: **re-synced onto upstream `890ed310`** ("small updates to
  DIV menu": the attenuators relabelled ADC1/ADC2; switching to Manual
  copies the loop's weight into the manual sliders; a
  `sanitize_man_values()` helper). Rebased on
  `resync/TEST-890ed310`. One conflict, textual: LC-030's
  `div_level_sensitive()` sat where upstream added its helper, so both
  were kept. The pre-rebase `TEST` is kept as
  `history/backup/TEST-pre-890ed310`. Then LC-034, LC-035, LT-018 and
  rule 10 (ADC naming), and the docs renamed (141 lines). PR #150 still
  applies cleanly.
- 2026-10-02: Pi 5 (CM5) `pi_bench` run recorded in `docs/bench/`; LC-033
  is 3.3× cheaper there paced, identical output.
- 2026-10-02: LT-017 (`pi_bench`) for arm64 figures; x86 reference in
  `docs/bench/`.
- 2026-10-02: LC-033 (the noise floor selects instead of sorting) and
  LT-016 (`bench_nf`), on `test/quickselect`.
- 2026-10-01: diversity takes `profiles.c`'s mode grouping (E5).
- 2026-10-01: LC-031 (E1, engine only, silent) and LC-032 (E2); LC-032's
  menu half is written up for dl1ycf in `menu-notes-dl1ycf.md`.
- 2026-10-01: dl1ycf's division of work recorded ("Who owns what: menu
  and engine"), with the engine reviewed against it: E1 to E8.
- 2026-10-01: **the noise-floor work landed** as LC-025, LC-027 to LC-030
  and LT-013 to LT-015, cut on `port/noise-floor` from the net difference
  of `test/noise-floor` (tag `noise-floor-eval-20261001`), not replayed.
  Calmer Best and Best's SNR from the floor merged into LC-028 after the
  former, measured alone, proved a coin toss. Same behaviour as the tag
  (bit-identical replays); each change checked to apply alone and revert
  from the tip. T-013 to T-018 added to `docs/test-findings.md`;
  `docs/archive/diversity/test-noisefloor.md`, `docs/archive/diversity/noise-floor-refactor.md` and
  `docs/archive/diversity/feature-att-calibration.md` come with it.

- 2026-10-01: **rebased onto upstream `f5a0ce9c`** ("continued work on
  auto diversity (unfinished)"), on `TEST-rebase-20261001`; the old
  series is `history/backup/TEST-pre-rebase-20261001`. The resync rule
  changes from merge to rebase. Upstream moved the per-reference slot
  store/recall into the menu and left `// DL1YCF: THIS MUST BE CORRECTED`
  in `div_settings_load()`; LC-026 answers it. Re-expressed on upstream's
  shape: LC-008 (now the widget refresh his comment asks for), LC-009,
  LC-012 (signal blocking instead of the removed flag), LC-016 and LC-017
  (in the menu's functions). LC-020 reduced to the label (upstream greys
  the window row). Dropped: LC-005 and LC-021 (upstream). Deferred:
  LC-003, LC-004 (client; see "Client/server: tracked, not fixed"). Taken
  from upstream and flagged: no menu refresh on a mode change, and no
  scheme-1 migration. LT-012 follows in the tools. Every source commit
  compiles; the unit suite passes; `test_capture` differs on 0 of 160
  blocks; `make DIVCAP=1` builds. Later the same day: PR #150 rebased
  onto `f5a0ce9c` (mergeable), #151 closed.

- 2026-09-30: `8a393217` (branch noise floor across frequency) ported,
  measured on 39 captures, and parked on `wip/lc-025-noise-floor`: the
  estimate is right, but Sum loses on 11 captures and Best collapses on
  one. See Pending.
- 2026-09-30: LC-022 to LC-024, the three faults from
  `feature/auto-diversity`: arm 0 follows RX1's ADC, the transmit-gap and
  reset races, and the Carrier/CW readout from the zero beat with the
  client's overlay repaint. LT-011 records the arm order in captures.
- 2026-09-30: merged upstream `TEST` at `b180b79a` (the menu's horizontal
  layout). Eight hunks in `diversity_menu.c`: upstream's layout and
  labels taken, our row table, hidden window row and removed rows kept.
  LC-005 is *Upstream* (dl1ycf made the same Invert fix). LC-021 fixes
  the spin-button casts `b180b79a` added, proposed as dl1ycf/pihpsdr#151.
  PR #150 rebased onto `b180b79a`.
- 2026-09-30: T-010 to T-012, three CW captures (40 m and 20 m contest,
  30 m beacon) through the CW reference; `score_cw.py` fixed (segments,
  bin order) and LC-018's figures re-scored.
- 2026-09-30: LC-020, the window row hidden while following the RX
  filter, and the tick relabelled "Follow RX Filter".
- 2026-09-30: LC-017 to LC-019 (the CW reference, key detection, the
  fresh-install CW seed) and LT-007 to LT-010 (`score_cw.py` and Findings
  AD-50/AD-51, `run_ref --ref cw` and its tone column, the LC-019 check,
  `test_cw`). Settled decision 4 added: averages age whether or not a
  gate accepts the block.
- 2026-09-30: T-009, a RADE V2 capture on the lower sideband under SSB
  interference, logged for later work (not analysed).
- 2026-09-30: T-008, three RADE V2 captures logged for a future V2
  correlator (not analysed).
- 2026-09-30: code review of everything on `TEST`. Fixups: LC-011 (dead
  Hang repair), LC-013 (a misplaced comment), LC-016 (the threshold
  comment), LC-012 (two comments), LC-009 (a 20 Hz window is no longer
  seeded over). Tooling: the capture removal note, `test_cw` ignored,
  the README's format number. Decided: fixup commits (rule 9);
  harness-only engine paths are kept local and deleted in the PR; the
  0.30 Window threshold is not migrated.
- 2026-09-30: T-002 to T-007 from five more captures (band noise, 40 m
  multipath, an antenna switch). Includes T-003: `score_rade`'s streams
  aren't independent, so one sync period (~8 frames) is within its noise.
- 2026-09-30: T-001, the first RADE capture on `TEST` (two stations on
  20 m), recorded in `docs/test-findings.md`: no regression against the
  feature branch, and the weak station is beyond any fixed combination.
- 2026-09-30: LC-016 (RADE V1's Min coherence retired) and LT-006.
- 2026-09-30: LC-015 (the "Measure on" row/reference mismatch) fixed,
  and opened as the first upstream PR, dl1ycf/pihpsdr#150.
- 2026-09-30: LC-014 (no RADE lock timeout) and LT-005. LC-011's
  description corrected, and "Settled decisions" added.
- 2026-09-30: LC-013 (notch carve-out) and LT-004 (notch replay and
  scoring) ported.
- 2026-09-30: LT-001 and LT-002 ported (capture recorder, test harness),
  with `docs/archive/diversity/diversity-measurements.md` and `docs/diversity-rade.md`.
- 2026-09-30: LC-010 to LC-012 ported (RADE resync, Hang pinned, gate
  noise floor).
- 2026-09-30: register created. Upstream `TEST` at `883243c0`. The eight
  local commits made on 2026-09-28 were re-cut into LC-001 … LC-009, and
  the 6 Hz default was dropped. The pre-split branch is kept as
  `history/backup/TEST-pre-split-20260930`.
- 2026-10-14: LC-058, a review for dead code and stale comments: two declarations
  nothing defines, a pointer to `DIV_REF_SCHEME`, three comments naming the
  removed Resolution control. Docs: the register front page, `open-items.md`
  and `upstream-reconcile.md` brought up to date; links to `diversity.md`,
  which is not on `TEST`, turned into plain text.
- 2026-10-15: upstream took LC-048 to LC-058 as `07ae1f56`, without the
  panadapter repaint in `diversity_client_set_status()`. `TEST` rebuilt on it
  (backup tag `backup/TEST-pre-rebase-20261015`; tooling and docs replayed,
  the LC commits not); the 13 `rx_panadapter_update()` test stubs removed
  (LT-032); the register moved LC-048 to LC-058 to accepted. Force-pushed with
  the owner's OK (`302a9149` to `2a0dd63c`, `--force-with-lease`). Decided to keep
  DIVCAP as a local option that never goes upstream. LC-059 (objective order
  Manual, Sum, Null, Best) discussed and recorded as a to-do.
- 2026-10-15: LC-059 and LC-060: the objective list (Manual, Sum, Null, Best)
  and the "Measure on" list are the enum order, so the menu needs no row
  mapping and `div_ref_rows[]` is gone. No props migration (decided: a test
  branch takes the break once); capture format 5 (LT-033); the wire is not
  bumped (his file, open). `reset_diversity_props.py` added (LT-034).
