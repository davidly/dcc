#!/usr/bin/env bash
# unit-par.sh [jobs]    (run from a repo or scratch-tree root)
#
# Runs every scripts/tests/test_*.py module as its own `unittest discover` process, N at a time, instead of one serial
# `unittest discover`. Per-module log, exit code and seconds go to build/unit/. Prints the total test count and the slowest
# modules; exit 0 only if every module passed. Modules each use a per-pid workspace under build/, so they are independent.
JOBS=${1:-$(nproc)}
rm -rf build/unit
mkdir -p build/unit
# slowest modules first so the longest one is not left to start last
SLOW="test_mir_type_fingerprints.py test_startup_layout.py test_mir_integer_optimization.py test_clang_oracle_gen.py"
{ for m in $SLOW; do [ -f "scripts/tests/$m" ] && echo "$m"; done
  ls scripts/tests/test_*.py | xargs -n1 basename | grep -vxF "$(echo $SLOW | tr ' ' '\n')"
} >build/unit/modules.txt
start=$(date +%s)
xargs -P "$JOBS" -I{} bash -c '
  m=$1; s=$(date +%s)
  python3 -m unittest discover -s scripts/tests -p "$m" >"build/unit/$m.log" 2>&1
  echo "$? $(( $(date +%s) - s ))" >"build/unit/$m.rc"' _ {} <build/unit/modules.txt
total=0 failed=0
while read -r m; do
  read -r rc secs <"build/unit/$m.rc"
  n=$(sed -n 's/^Ran \([0-9]*\) test.*/\1/p' "build/unit/$m.log" | tail -n1)
  total=$((total + ${n:-0}))
  if [ "$rc" != 0 ]; then
    failed=$((failed + 1))
    echo "FAIL $m rc=$rc"
    tail -n 25 "build/unit/$m.log" | cut -c1-200 | sed 's/^/    /'
  fi
  echo "$secs $m ${n:-0}" >>build/unit/times.txt
done <build/unit/modules.txt
echo "unit-par: $total tests in $(wc -l <build/unit/modules.txt) modules, $failed failed, $(( $(date +%s) - start ))s wall"
echo "slowest:"; sort -rn build/unit/times.txt | head -5 | sed 's/^/    /'
[ "$failed" -eq 0 ]
