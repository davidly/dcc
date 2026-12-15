#!/bin/sh
# dump.sh <tag> <worktree> <apps-file> [ENV=V ...] : diagnostic MIR dump (DCC_MIR_REPORT) of tests/<app>.c, one process at a time;
# writes dumps/<tag>/<app>.mac and <app>.rep (filtered stderr). Diagnostic only, small app lists.
here=$(dirname "$(readlink -f "$0")")
tag=$1; wt=$2; apps=$3; shift 3
out="$here/dumps/$tag"; mkdir -p "$out"
cd "$wt" || exit 2
while read -r app; do
    env "$@" DCC_MIR_REPORT=1 DCC_MIR_MACHINE_REPORT=1 DCC_MIR_SELECT_REPORT=1 \
        timeout -k 10 120 ./dcc -I. -ffloatio -flongio "tests/$app.c" -o "$out/$app.mac" 2>&1 >/dev/null |
        grep -E '^; MIR function=|^; +[0-9]+ |^; MIR selection|^; MIR summary|^; MIR allocation|accept=' > "$out/$app.rep"
done < "$apps"
echo "dump $tag done"
