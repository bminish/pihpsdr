#!/bin/bash
# Build librade with two RADE V2 decoders, to compare model weights by ear:
# rade_c at upstream HEAD, with a pull request that retrains the V2 decoder
# applied on top (#50: longer echoes), the weights it replaces kept beside
# them, and rade_c-two-decoders.patch, which runs both on the same latents.
# piHPSDR built on it has the Old / New / Both switch in the RADE window.
#
#   RADE_PR=50          the pull request
#   RADE_REV=<rev>      what to apply it to (default: upstream HEAD)
#   RADE_SRC_DIR, RADE_BLD_DIR: as for build_rade.sh
#
# Same directories as build_rade.sh, which undoes this: run that again to go
# back to plain upstream. Rebuild piHPSDR after either (make clean; make).
# The commits made here are local to the rade_c clone; nothing is pushed.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
SRC="${RADE_SRC_DIR:-$ROOT/third_party/rade_c-src}"
PR="${RADE_PR:-50}"
W=src/rade_dec_v2_data.c
[ -d "$SRC/.git" ] || git clone https://github.com/freedv/rade_c "$SRC"
if [ -n "$(git -C "$SRC" status --porcelain --untracked-files=no)" ]; then
  echo "build_rade_ab.sh: $SRC has uncommitted changes" >&2; exit 1
fi
git -C "$SRC" fetch -q origin "+refs/pull/$PR/head:refs/remotes/origin/pr-$PR"
git -C "$SRC" fetch -q origin
git -C "$SRC" remote set-head origin -a > /dev/null 2>&1 || true
BASE=$(git -C "$SRC" rev-parse --verify "${RADE_REV:-origin/HEAD}^{commit}")
FORK=$(git -C "$SRC" merge-base "$BASE" "origin/pr-$PR")
if [ "$FORK" = "$(git -C "$SRC" rev-parse "origin/pr-$PR")" ]; then
  echo "build_rade_ab.sh: PR #$PR is already in $BASE; set RADE_REV to a commit from before it" >&2; exit 1
fi
git -C "$SRC" checkout -q --detach "$BASE"
git -C "$SRC" cherry-pick "$FORK..origin/pr-$PR" > /dev/null ||
  { git -C "$SRC" cherry-pick --abort; echo "build_rade_ab.sh: PR #$PR does not apply to $BASE" >&2; exit 1; }
if git -C "$SRC" diff --quiet "$BASE" HEAD -- "$W"; then
  echo "build_rade_ab.sh: PR #$PR does not change the V2 decoder weights" >&2; exit 1
fi
# the weights before the PR, under names that do not clash
git -C "$SRC" show "$BASE:$W" |
  sed -e 's/\bradedecv2_arrays\b/radedecv2_old_arrays/' -e 's/\binit_radedecv2\b/init_radedecv2_old/' \
  > "$SRC/src/rade_dec_v2_old_data.c"
git -C "$SRC" apply --index "$HERE/rade_c-two-decoders.patch"
git -C "$SRC" add src/rade_dec_v2_old_data.c
git -C "$SRC" commit -q -m "Local A/B build: two V2 decoders (piHPSDR tools/rade/build_rade_ab.sh)"
echo "rade_c $(git -C "$SRC" rev-parse --short "$BASE") + PR #$PR ($(git -C "$SRC" rev-parse --short "origin/pr-$PR")) + two decoders"
RADE_REV=$(git -C "$SRC" rev-parse HEAD) "$HERE/build_rade.sh"
