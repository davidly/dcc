#!/usr/bin/env bash
# remote-gate.sh <repo-or-worktree> <task> <fast|full> [focus-apps]
#
# Same stages as gate.sh, but the build, unit, diagnostics, known-bugs and runall stages run on the second machine
# (REMOTE_HOST, default the first non-local host of hosts.conf, e.g. `mint`) in the scratch dir ~/dcc-sync-orch-gate-<task>, which this script deletes first and on success.
# git-based stages (diff-check, perf-rows) and the history line run locally. Never touches ~/GitHub/dcc or ~/dcc-sync on mint.
# History line: "<sha> <tier> PASS|FAIL clean|DIRTY <date> <host>" in <repo>/build/gate/history.txt (remote results are
# valid for the tree rsynced here; this script records the sha of the local HEAD and whether the tree was clean).
# Never use the result to update perf baselines.
REPO=$(readlink -f "${1:?usage: remote-gate.sh <repo> <task> <fast|full> [focus-apps]}") || exit 2
TASK=${2:?task name (letters, digits, dash)}
TIER=${3:-fast}
FOCUS=${4:-}
BASE=${GATE_BASE:-main}
HERE_DIR="$(dirname "$(readlink -f "$0")")"
ORCH_HOME="${DCC_ORCH_HOME:-$HOME/dcc-plan}"
CONF="$ORCH_HOME/hosts.conf"
[ -f "$CONF" ] || CONF="$HERE_DIR/hosts.conf.example"
RHOST=${REMOTE_HOST:-$(awk '$1 !~ /^#/ && $2 != "local" && NF >= 3 { print $2; exit }' "$CONF")}
[ -n "$RHOST" ] || { echo "no remote host (REMOTE_HOST unset and none in $CONF)"; exit 2; }
RJOBS=${REMOTE_JOBS:-$(awk -v h="$RHOST" '$2 == h && $1 !~ /^#/ { print $3; exit }' "$CONF")}
RJOBS=${RJOBS:-24}
RDIR="dcc-sync-orch-gate-$TASK"
LOGDIR="$REPO/build/gate"
mkdir -p "$LOGDIR" || exit 2
cd "$REPO" || exit 2
ssh -o BatchMode=yes -o ConnectTimeout=10 "$RHOST" true || { echo "$RHOST unreachable (key auth failed?): stop and tell the user"; exit 2; }
overall=0
SHA=$(git rev-parse --short HEAD)
dirty=clean
[ -n "$(git status --porcelain --untracked-files=no | grep -v '\.vscode/settings.json')" ] && dirty=DIRTY

start=$(date +%s)
ssh "$RHOST" "rm -rf ~/$RDIR && mkdir -p ~/$RDIR" || exit 2
git ls-files -z --cached --others --exclude-standard | rsync -a --from0 --files-from=- . "$RHOST:$RDIR/" || { echo "FAIL sync"; exit 2; }
rsync -a "$HERE_DIR/unit-par.sh" "$RHOST:$RDIR/unit-par.sh" || { echo "FAIL sync unit-par"; exit 2; }
echo "synced $SHA ($dirty) to $RHOST:$RDIR in $(( $(date +%s) - start ))s"

# remote stages: prints one PASS/FAIL line per stage, logs in ~/$RDIR/build/gate/
ssh "$RHOST" "bash -s -- '$RDIR' '$TIER' '$FOCUS' '$RJOBS'" <<'REMOTE' | tee "$LOGDIR/$RHOST-summary.txt"
RDIR=$1; TIER=$2; FOCUS=$3; JOBS=$4
export PATH="$HOME/GitHub/ntvcm:$PATH"
cd "$HOME/$RDIR" || exit 2
unset DCC_RUNTIME  # test the runtime of the tree, not an installed one
mkdir -p build/gate
STRICT="DCC_MIR_REQUIRE_COMPLETE=1 DCC_MIR_REQUIRE_EMIT=1"
overall=0
run() {
  local name=$1 cmd=$2 start rc secs
  start=$(date +%s)
  flock /tmp/dcc-heavy.lock bash -c "$cmd" >"build/gate/$name.log" 2>&1; rc=$?
  secs=$(( $(date +%s) - start ))
  if [ $rc -eq 0 ]; then echo "PASS $name (${secs}s)"
  else echo "FAIL $name rc=$rc (${secs}s)"; tail -n 15 "build/gate/$name.log" | cut -c1-200 | sed 's/^/    /'; overall=1; fi
  return $rc
}
run build "python3 scripts/build-dcc.py --skip-debug-host --jobs $JOBS" || { echo "REMOTE FAIL"; exit 1; }
run unit "bash ./unit-par.sh $JOBS"
run diagnostics "python3 scripts/run-diagnostics.py --jobs $JOBS"
run known-bugs "python3 scripts/run-known-bugs.py"
[ -n "$FOCUS" ] && run focus "env $STRICT python3 scripts/runall.py --apps $FOCUS --mode full --timeout 30 --failures-only"
if [ "$TIER" = full ]; then
  run mir-host "cmake -S src/dcc -B build/mir-host -DCMAKE_BUILD_TYPE=Debug -DDCC_BUILD_MIR_TESTS=ON \
    -DDCC_RUNTIME_OUTPUT_DIRECTORY='$PWD/build/mir-host/bin' &&
    cmake --build build/mir-host --parallel $JOBS && ctest --test-dir build/mir-host -C Debug --output-on-failure"
  run runall-stack "env $STRICT python3 scripts/runall.py --mode full --extended --timeout 30 --failures-only"
  run runall-nostack "env $STRICT python3 scripts/runall.py --mode full --extended --no-stack-check --timeout 30 --failures-only"
fi
[ $overall -eq 0 ] && echo "REMOTE PASS" || echo "REMOTE FAIL"
exit $overall
REMOTE
rrc=${PIPESTATUS[0]}
[ "$rrc" -ne 0 ] && overall=1
rsync -a "$RHOST:$RDIR/build/gate/" "$LOGDIR/$RHOST/" 2>/dev/null

# local git-based stages (the remote tree has no .git)
if git diff --check && git diff --check "$BASE"...HEAD; then echo "PASS diff-check"; else echo "FAIL diff-check"; overall=1; fi
if python3 "$(dirname "$(readlink -f "$0")")/perf_rows.py" . "$BASE"; then echo "PASS perf-rows"; else echo "FAIL perf-rows"; overall=1; fi

echo "$SHA $TIER $([ $overall -eq 0 ] && echo PASS || echo FAIL) $dirty $(date -Is) $RHOST" >> "$LOGDIR/history.txt"
[ $overall -eq 0 ] && ssh "$RHOST" "rm -rf ~/$RDIR"
[ $overall -eq 0 ] && echo "GATE $TIER PASS ($RHOST, $(( $(date +%s) - start ))s)" || echo "GATE $TIER FAIL ($RHOST; remote dir ~/$RDIR kept for inspection, logs in $LOGDIR/$RHOST)"
exit $overall
