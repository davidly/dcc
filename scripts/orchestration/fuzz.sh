#!/usr/bin/env bash
# fuzz.sh <repo-or-worktree> <BLK1|BLK2|FLT|FRONT> [work-name]
#
# One limited clang-oracle fuzz window from plan section 0.5, under the machine-wide heavy lock.
#   BLK1  200 integer seeds around the block-local typing fixes
#   BLK2  200 integer seeds around the block-pointer fixes
#   FLT   120 float seeds
#   FRONT 34 frontend seeds (1-34)
# Work dir: <repo>/build/fuzz-<work-name> ; log: <repo>/build/fuzz-<work-name>.log
# Prints the tally. Exit 0 only if the driver exits 0. Never pass more seeds than these windows.
REPO=$(readlink -f "${1:?usage: fuzz.sh <repo> <BLK1|BLK2|FLT|FRONT> [work-name]}") || exit 2
WIN=${2:?window}
NAME=${3:-$WIN}
LOCK=${DCC_HEAVY_LOCK:-/tmp/dcc-heavy.lock}
JOBS=${FUZZ_JOBS:-6}
cd "$REPO" || exit 2
case "$WIN" in
  BLK1)  ARGS=(--seeds 53964-54003,58652-58691,66436-66475,67047-67086,69961-70000 --configs production --off known --timeout 6) ;;
  BLK2)  ARGS=(--seeds 11460-11499,17444-17483,19000-19039,20200-20239,26400-26439 --configs production --off known --timeout 6) ;;
  FLT)   ARGS=(--gen float --seeds 9408-9447,11294-11333,14552-14591 --configs production --timeout 6) ;;
  FRONT) ARGS=(--gen frontend --seeds 1-34 --configs production) ;;
  *) echo "unknown window $WIN (BLK1|BLK2|FLT|FRONT)"; exit 2 ;;
esac
start=$(date +%s)
flock "$LOCK" python3 scripts/clang-oracle-fuzz.py "${ARGS[@]}" --jobs "$JOBS" --work "build/fuzz-$NAME" \
  >"build/fuzz-$NAME.log" 2>&1
rc=$?
echo "fuzz $WIN rc=$rc ($(( $(date +%s) - start ))s) log=build/fuzz-$NAME.log"
tail -n 25 "build/fuzz-$NAME.log" | cut -c1-200 | sed 's/^/    /'
exit $rc
