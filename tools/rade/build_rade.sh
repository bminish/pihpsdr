#!/bin/bash
# Fetch and build librade (freedv/rade_c) at upstream HEAD (rade_c is in
# rapid development and we follow it). Set RADE_REV=<commit|tag|branch> to
# build a specific revision instead, e.g. to reproduce a baseline
# (the V1 baselines in docs/archive/rade/progress.md were measured at b3e3748,
# the V2 correlator comparison in docs/diversity-radeV2-cp.md at cc17222).
# Output: third_party/rade_c-src (source), third_party/rade_c-build (build).
# Both are untracked. Run it again to update; the revision built is printed
# and written to third_party/rade_c-build/librade.rev.
# After an update, rebuild piHPSDR (make clean; make RADE_NATIVE=ON).
# One fix that upstream does not have yet is put on top, as a commit in the
# rade_c clone only: tools/rade/patches/rade_c-long-echo-sync.patch (V2 lost
# lock on echoes of more than 4 ms). It is left out when rade_c has it already;
# the revision then reads <commit> and not <commit>+long-echo. If it no longer
# applies the script stops. RADE_PATCHES=0 builds rade_c as it is, e.g. for
# the baselines.
# RADE_SRC_DIR and RADE_BLD_DIR build somewhere else, e.g. to try a newer
# rade_c beside the one in use; piHPSDR then takes the same two
# (make RADE_SRC_DIR=... RADE_BLD_DIR=...).
set -e
for tool in git cmake cc; do
  command -v "$tool" > /dev/null || { echo "build_rade.sh: '$tool' is needed and was not found" >&2; exit 1; }
done
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="${RADE_SRC_DIR:-$ROOT/third_party/rade_c-src}"
BLD="${RADE_BLD_DIR:-$ROOT/third_party/rade_c-build}"
[ -d "$SRC/.git" ] || git clone https://github.com/freedv/rade_c "$SRC"
git -C "$SRC" fetch -q origin
if [ -n "$RADE_REV" ]; then
  REV="$RADE_REV"
else
  git -C "$SRC" remote set-head origin -a > /dev/null 2>&1 || true
  REV=origin/HEAD
fi
git -C "$SRC" checkout -q --detach "$REV"
BUILT=$(git -C "$SRC" rev-parse --short HEAD)
PATCH="$ROOT/tools/rade/patches/rade_c-long-echo-sync.patch"
if [ "${RADE_PATCHES:-1}" = 0 ]; then
  echo "rade_c $BUILT as it is, without the long-echo fix (RADE_PATCHES=0)"
elif grep -q TIMING_DROP_SYMS "$SRC/src/rade_rx_v2.c" 2> /dev/null; then
  echo "rade_c $BUILT has the long-echo fix already"
else
  git -C "$SRC" apply --index "$PATCH" || {
    echo "build_rade.sh: the long-echo fix does not apply to rade_c $BUILT; RADE_PATCHES=0 builds without it" >&2; exit 1; }
  git -C "$SRC" -c user.name=piHPSDR -c user.email=build_rade@localhost commit -q --no-gpg-sign \
    -m "Local: V2 long-echo sync fix (piHPSDR tools/rade/build_rade.sh)"
  BUILT="$BUILT+long-echo"
fi
cmake -S "$SRC" -B "$BLD" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BLD" -j"$(nproc)"
LIB=$(ls "$BLD"/src/librade.so* 2> /dev/null | head -1)
[ -n "$LIB" ] || { echo "build_rade.sh: the build finished but $BLD/src/librade.so is missing" >&2; exit 1; }
echo "$BUILT" > "$BLD/librade.rev"
echo "librade commit: $(cat "$BLD/librade.rev")"
echo "librade: $LIB"
