#!/bin/bash
# Build librade with three RADE V2 decoders, to compare them by ear and by
# score: the experimental two-antenna one (branch diversity-v2-rx of our own
# rade_c fork), and for one signal those of pull request 50 (retrained for
# longer echoes) and the weights it replaces, kept beside them.
# rade_c-diversity-ab.patch runs the two single ones on the same latents and
# lets the scoring tool load the weights of a training run. piHPSDR built on
# it has the V2 decoder row in the RADE window; see tools/rade/score too.
#
#   RADE_DIV_REPO=<dir>   the fork (default: ../rade_c beside this tree);
#                         only read, by git fetch
#   RADE_DIV_REV=<rev>    what to take from it (default: diversity-v2-rx)
#   RADE_PR=50            the pull request
#   RADE_SRC_DIR, RADE_BLD_DIR: as for build_rade.sh
#
# Same directories as build_rade.sh, which undoes this: run that again to go
# back to plain upstream. Rebuild piHPSDR after either (make clean; make).
# The commits made here are local to the rade_c clone; nothing is pushed.
# The commit that was checked out before is kept under a tag, before-<commit>.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
SRC="${RADE_SRC_DIR:-$ROOT/third_party/rade_c-src}"
DIV="${RADE_DIV_REPO:-$ROOT/../rade_c}"
DIV_REV="${RADE_DIV_REV:-diversity-v2-rx}"
PR="${RADE_PR:-50}"
W=src/rade_dec_v2_data.c
git -C "$DIV" rev-parse --verify -q "$DIV_REV^{commit}" > /dev/null ||
  { echo "build_rade_div.sh: no $DIV_REV in $DIV (set RADE_DIV_REPO, RADE_DIV_REV)" >&2; exit 1; }
DIV="$(cd "$DIV" && pwd)"
[ -d "$SRC/.git" ] || git clone https://github.com/freedv/rade_c "$SRC"
if [ -n "$(git -C "$SRC" status --porcelain --untracked-files=no)" ]; then
  echo "build_rade_div.sh: $SRC has uncommitted changes" >&2; exit 1
fi
git -C "$SRC" tag -f "before-$(git -C "$SRC" rev-parse --short HEAD)" HEAD > /dev/null
BASE=$(git -C "$DIV" rev-parse "$DIV_REV^{commit}")
git -C "$SRC" fetch -q "$DIV" "$DIV_REV"
git -C "$SRC" fetch -q origin "+refs/pull/$PR/head:refs/remotes/origin/pr-$PR"
FORK=$(git -C "$SRC" merge-base "$BASE" "origin/pr-$PR")
if [ "$FORK" = "$(git -C "$SRC" rev-parse "origin/pr-$PR")" ]; then
  echo "build_rade_div.sh: PR #$PR is already in $DIV_REV; there would be no old weights to compare" >&2; exit 1
fi
git -C "$SRC" checkout -q --detach "$BASE"
git -C "$SRC" cherry-pick "$FORK..origin/pr-$PR" > /dev/null ||
  { git -C "$SRC" cherry-pick --abort; echo "build_rade_div.sh: PR #$PR does not apply to $DIV_REV" >&2; exit 1; }
if git -C "$SRC" diff --quiet "$BASE" HEAD -- "$W"; then
  echo "build_rade_div.sh: PR #$PR does not change the V2 decoder weights" >&2; exit 1
fi
# the weights before the PR, under names that do not clash
git -C "$SRC" show "$BASE:$W" |
  sed -e 's/\bradedecv2_arrays\b/radedecv2_old_arrays/' -e 's/\binit_radedecv2\b/init_radedecv2_old/' \
  > "$SRC/src/rade_dec_v2_old_data.c"
git -C "$SRC" apply --index "$HERE/rade_c-diversity-ab.patch"
git -C "$SRC" add src/rade_dec_v2_old_data.c
git -C "$SRC" commit -q -m "Local comparison build: two-antenna V2 decoder, PR #$PR and the old weights (piHPSDR tools/rade/build_rade_div.sh)"
echo "rade_c $DIV_REV $(git -C "$SRC" rev-parse --short "$BASE") + PR #$PR ($(git -C "$SRC" rev-parse --short "origin/pr-$PR")) + old weights"
RADE_REV=$(git -C "$SRC" rev-parse HEAD) "$HERE/build_rade.sh"
