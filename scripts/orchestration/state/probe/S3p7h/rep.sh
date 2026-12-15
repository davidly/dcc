#!/bin/sh
# rep.sh <tree> <app> [ENV=VAL ...]: compile tests/<app>.c on s3p7h-<tree> with the runall perf flags (stack check) and
# DCC_MIR_COST_REPORT=1 plus any extra env; writes r/<tree>-<app>.mac and r/<tree>-<app>.rep (stderr).
here=$(dirname "$(readlink -f "$0")")
t=$1; app=$2; shift 2
case $t in */*) wt=$t; tn=$(basename "$t") ;; *) wt=/home/dave/dcc-wt/s3p7h-$t; tn=$t ;; esac
mkdir -p "$here/r"
cd "$wt" || exit 2
env DCC_MIR_COST_REPORT=1 "$@" timeout -k 10 120 ./dcc -fstack-check -stack 512 -ffloatio -flongio -I . tests/$app.c \
    -o "$here/r/$tn-$app.mac" 2>"$here/r/$tn-$app.rep"
echo "rc=$? $here/r/$tn-$app.rep"
