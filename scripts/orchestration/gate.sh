#!/usr/bin/env bash
# gate.sh <repo-or-worktree> <fast|full> [focus-apps-comma-list]
#
# Runs the plan's standard gate (section 0.4) in a repo or worktree and prints a SHORT summary.
# Full logs: <repo>/build/gate/<stage>.log ; history: <repo>/build/gate/history.txt
#   fast: build, unit tests, diagnostics, known-bugs, diff --check, perf-rows (perf_rows.py: a perf
#         row may go down or be appended vs the merge-base with $GATE_BASE, never up or away), optional strict focus apps
#   full: fast + MIR host tests + strict runall --mode full --extended (stack-check, then --no-stack-check)
# runall is "heavy": it takes /tmp/dcc-heavy.lock so only ONE heavy job runs machine-wide
# (runall and fuzz each use every core). Waiting for the lock counts toward a stage's seconds.
# Not covered here (run by hand when the batch says so): MIR host tests with ASan/UBSan,
# debug-host ctest, DCC_MIR_CACHE_VERIFY, raw-output gate RG.
# Exit 0 only if every stage passed.
REPO=$(readlink -f "${1:?usage: gate.sh <repo> <fast|full> [focus-apps]}") || exit 2
TIER=${2:-fast}
FOCUS=${3:-}
BASE=${GATE_BASE:-main}
LOCK=${DCC_HEAVY_LOCK:-/tmp/dcc-heavy.lock}
JOBS=${GATE_JOBS:-4}
LOGDIR="$REPO/build/gate"
mkdir -p "$LOGDIR" || exit 2
cd "$REPO" || exit 2
unset DCC_RUNTIME  # test the runtime of the tree, not an installed one
STRICT="DCC_MIR_REQUIRE_COMPLETE=1 DCC_MIR_REQUIRE_EMIT=1"
overall=0

run() { # name light|heavy command
  local name=$1 kind=$2 cmd=$3 start rc secs
  start=$(date +%s)
  if [ "$kind" = heavy ]; then
    flock "$LOCK" bash -c "$cmd" >"$LOGDIR/$name.log" 2>&1; rc=$?
  else
    bash -c "$cmd" >"$LOGDIR/$name.log" 2>&1; rc=$?
  fi
  secs=$(( $(date +%s) - start ))
  if [ $rc -eq 0 ]; then
    echo "PASS $name (${secs}s)"
  else
    echo "FAIL $name rc=$rc (${secs}s) log=$LOGDIR/$name.log"
    tail -n 15 "$LOGDIR/$name.log" | cut -c1-200 | sed 's/^/    /'
    overall=1
  fi
  return $rc
}

finish() {
  local dirty=clean
  [ -n "$(git status --porcelain --untracked-files=no | grep -v '\.vscode/settings.json')" ] && dirty=DIRTY
  echo "$(git rev-parse --short HEAD) $TIER $([ $overall -eq 0 ] && echo PASS || echo FAIL) $dirty $(date -Is)" >> "$LOGDIR/history.txt"
  [ $overall -eq 0 ] && echo "GATE $TIER PASS" || echo "GATE $TIER FAIL"
  exit $overall
}

run build light "python3 scripts/build-dcc.py --skip-debug-host --jobs $JOBS" || finish
run unit light "bash $(dirname "$(readlink -f "$0")")/unit-par.sh ${UNIT_JOBS:-8}"
run diagnostics light "python3 scripts/run-diagnostics.py --jobs $JOBS"
run known-bugs light "python3 scripts/run-known-bugs.py"
run diff-check light "git diff --check && git diff --check $BASE...HEAD"
run perf-rows light "python3 $(dirname "$(readlink -f "$0")")/perf_rows.py . $BASE"
if [ -n "$FOCUS" ]; then
  run focus heavy "env $STRICT python3 scripts/runall.py --apps $FOCUS --mode full --timeout 30 --failures-only"
fi
if [ "$TIER" = full ]; then
  run mir-host light "cmake -S src/dcc -B build/mir-host -DCMAKE_BUILD_TYPE=Debug -DDCC_BUILD_MIR_TESTS=ON \
    -DDCC_RUNTIME_OUTPUT_DIRECTORY='$REPO/build/mir-host/bin' &&
    cmake --build build/mir-host --parallel $JOBS && ctest --test-dir build/mir-host -C Debug --output-on-failure"
  run runall-stack heavy "env $STRICT python3 scripts/runall.py --mode full --extended --timeout 30 --failures-only"
  run runall-nostack heavy "env $STRICT python3 scripts/runall.py --mode full --extended --no-stack-check --timeout 30 --failures-only"
fi
finish
