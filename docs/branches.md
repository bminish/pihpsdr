# Branches

What each branch in this fork (`gitea`, and `origin`, `bminish/pihpsdr`) is for, and
where old work goes. Written 2026-10-30, updated 2026-12-31. Upstream is `dl1ycf/pihpsdr`;
nothing is ever pushed there.

## Live branches

| Branch | What it is | Safe for others? |
|---|---|---|
| `master` | Follows upstream `master`. | Yes |
| `TEST` | `upstream/TEST` plus our local layer: the changes not upstream yet (LC-087 to LC-089), the capture recorder (`make DIVCAP=1`), the test harness and tools, and the docs. | Yes. The latest tested diversity state. |
| `feature/diversity` | Was kept at the same commit as `TEST`. Local only now, and no longer moved with it: use `TEST`. | No, out of date |
| `feature/diversity-binaural` | `TEST` plus the binaural work: the ear split (a left and a right ear from the two antennas), the shared AGC link, Balance ATT, the Link AGC menu row, and the RADE V2 captures; since 2026-11-21 also the CW side tone and tap fix (LC-064, LC-065) and LC-077 to LC-081. Rebased onto `TEST` 2026-12-29. Series and state: `docs/binaural/README.md`. | **No, highly experimental.** Expect it to be rebased and its history rewritten. |
| `feature/rade-native` | `TEST` plus the native RADE work (RADE V1 and V2 run inside piHPSDR through `librade`, the Reporter, the log viewer, the air tests) and the RADE V2 diversity reference (LC-069 to LC-076; it was LC-064 to LC-068 before the 2026-11-11 renumbering), with its V2 captures T-027 to T-030. Rebased onto `TEST` 2026-12-29; `librade` is built separately (see `README.md`). | No, experimental |
| `feature/synth-sidetone` | `TEST` plus the synthesised CW side tone (LC-064) and its tools (LT-039), as a patch series for review, including the optional PipeWire quantum-128 commit. Still on the `TEST` of 2026-12-16. | Review copy |
| `fix/keyer-lost-first-tap` | One commit (LC-065): a short paddle tap is no longer lost while the keyer waits for TX. On an older `TEST`, on the remotes only; also carried by `feature/diversity-binaural`. | Patch branch |
| `feature/cw-synth-sidetone` | The CW working line the side tone and keyer fixes came from (LC-064 to LC-066). Retired, in this clone only; the CW work continues on `devtest/everything`. | Finished |
| `devel/wdsp220` | `TEST` plus the WDSP Null console (LC-083) and LC-084: WDSP 2.20's Adaptive Null Estimator beside our engine, for comparison. Plan, summary and test order in [wdsp220-plan.md](wdsp220-plan.md) and [wdsp220-summary.md](wdsp220-summary.md). **Devel only, no plan to ship.** | No, development branch |
| `devtest/everything` | Everything together, for the operator to test from one build: `devel/wdsp220` with `feature/rade-native` and `feature/diversity-binaural` merged in, plus what only this branch has (WDSP as a Mode, the TCI diversity commands, the MIDI virtual-card fix, RADE over the ear split, the CW break-in tooling and CW docs). `feature/synth-sidetone` is not merged: its one extra commit is the quantum-128 setting, and we keep upstream's 256. Rebuilt 2026-12-29: [wdsp220-summary.md](wdsp220-summary.md#the-devtesteverything-build-rebuilt-2026-12-29-on-upstream-test-1cd218bd). Since 2026-12-31 also LC-090 (merged from `feature/rade-native`) and an interim fix that makes WDSP's Floor and NNR follow the CTUN, RIT and CW offset (`src/receiver.c`; the proper fix is an open item on `devel/wdsp220`). Holds the master register, [changes.md](changes.md). | No, working branch |
| `devtest/Joker` | `devtest/everything` plus the joke commits of 2026-11-25 (wavelength in the VFO and Reporter) and, since 2026-12-31, a trial tool: RADE V2 decoders side by side, Single (old or rade_c PR #50 weights) / Dual (our experimental two-antenna decoder, rade_c branch `diversity-v2-rx`, since 2027-01-02 `ce4fa98`, the Run 3 weights (seed 202), with the fixes for long echoes and a weak second antenna) / Both, with `tools/rade/score` to score them. In use for on-air tests; fixes made there are brought here, the jokes and the trial stay there. | No |
| `fix/diversity-flat-weighting-TEST` | PR #149 to upstream, closed unmerged 2026-11-05. | Finished |
| `fix/p2-unused-adc-bpf-bypass-master` | PR #140 to upstream, closed unmerged 2026-11-16. | Finished |

`TEST` tracks `upstream/TEST` locally, so `git pull` on it pulls from
upstream, not from `origin`.

## Numbers

LC and LT numbers are shared by all branches. The next free ones are **LC-096** and **LT-052**; the master list is
[changes.md](changes.md). Test findings T-026 to T-030 were each used twice, by two branches that have since met here;
the heading of [test-findings.md](test-findings.md) says which is which. They are not renumbered.

## Archive: `history/`

Finished, superseded or abandoned work is kept as `history/<topic>/<name>`.
Nothing there is maintained and nothing is rebased; these branches are in this clone only, not on `gitea` or `origin`. Today's contents,
all under `history/diversity/`:

- `binaural`, `binaural-2`, `binaural-agc-link`, `binaural-ui-test`: earlier binaural lines
- `auto-diversity`, `auto-bins`, `autobins-renum`: the auto-diversity and bin work (upstream took it)
- `noise-correlator`, `noise-floor-wip`, `phasing-analysis`, `radeV1-eq`, `radev1-level`, `radeV2-correlator`, `rade-abandoned`: measurement and RADE studies
- `pr-menu-ref-row`: a PR branch with no PR open

A branch moves into `history/` with `git branch -m <old> history/<topic>/<new>`,
then a push of the new name, then deleting the old name on `origin`.

## Backups are tags, not branches

Before any rebase or force-push, the old tip is kept as a tag,
`backup/<branch>-pre-rebase-<date>` (or `-pre-amend-rebase-`). Those from
2026-11 on are pushed to the remotes as well; the older ones are in this clone
only. Tags stay out of the branch list. To look at one,
`git switch --detach backup/TEST-pre-rebase-20261030`.

## Bundled and removed from `origin`

The old pipewire, upstream-PR and TCI-doc branches (15, from June to
September 2026) are in
`~/sdr/archive/pihpsdr-history-pipewire-upstream-20261030.bundle`
and no longer on `origin` or in this clone. To bring them back:

```
git fetch ~/sdr/archive/pihpsdr-history-pipewire-upstream-20261030.bundle \
    'refs/heads/*:refs/heads/*'
```

## Rules

- A new experiment starts as `feature/<name>` or `test/<name>`. When it is
  finished or superseded it moves to `history/`.
- Rebase onto `TEST` after `TEST` is re-synced with upstream. Tag the old
  tip first. A force-push needs the owner's OK, and goes to `gitea` and
  `origin`, never upstream.
- Captures, props files, databases and patches are never committed or
  pushed (`wav/` and `captures/` are in `.gitignore`). The record of a
  capture is its entry in [test-findings.md](test-findings.md).
- The branch workflow in detail: [changes/git-workflow.md](archive/diversity/changes/git-workflow.md).
  The history of each re-sync: [changes/history.md](changes/history.md).
