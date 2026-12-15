#!/bin/sh
# cyc.sh <worktree> <app> <peep|nopeep> [ENV=V ...] : build tests/<app>.c with dccmake in a scratch dir and print the ntvcm cycle line.
# Single-app probe (like chk.sh); not a corpus loop.
here=$(dirname "$(readlink -f "$0")")
wt=$1; app=$2; mode=$3; shift 3
d="$here/w-cyc-$(basename "$wt")-$app-$mode"
rm -rf "$d"; mkdir -p "$d"
cd "$wt" || exit 2
env "$@" ./dccmake dcc-input="tests/$app.c" dcc-output=T dcc-build-dir="$d" dcc-peep=$( [ "$mode" = peep ] && echo true || echo false ) \
    dcc-stack-check=true dcc-floatio=true dcc-flongio=true ntvcm-tool=ntvcm > "$d/log" 2>&1 || { echo BUILDFAIL; tail -3 "$d/log"; exit 1; }
args=""
[ -f "tests/$app.args" ] && args=$(cat "tests/$app.args")
(cd "$d" && timeout -k 5 60 ntvcm -p -s:0 T.COM $args 2>&1 | grep -E "Z80 +cycles" ) | tr -s ' '
size=$(wc -c < "$d/T.COM"); echo "COM=$size"
rm -rf "$d"
