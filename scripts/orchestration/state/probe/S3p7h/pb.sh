#!/bin/sh
# pb.sh <app> [tree-suffix ...]: build tests/<app>.c on s3p7h-<tree> (default: par flip) in peep and nopeep with the
# runall perf configuration (DCC_FORCE_STACK_CHECK=1, floatio/longio), run it under ntvcm -p, and print cycles and COM
# size. Output dirs: b/<tree>-<app>-<mode>/ (keeps <APP>.MAC; the peep .MAC is post-dccpeep).
# A tree suffix containing '/' is used as an absolute worktree path.
here=$(dirname "$(readlink -f "$0")")
app=$1; shift
trees=${*:-par flip}
mkdir -p "$here/b"
for t in $trees; do
    case $t in */*) wt=$t; tn=$(basename "$t") ;; *) wt=/home/dave/dcc-wt/s3p7h-$t; tn=$t ;; esac
    for m in peep nopeep; do
        d="$here/b/$tn-$app-$m"
        rm -rf "$d"
        p=false; [ $m = peep ] && p=true
        (cd "$wt" && DCC_FORCE_STACK_CHECK=1 timeout -k 10 120 ./dccmake dcc-input=tests/$app.c \
            dcc-output=$app dcc-build-dir="$d" dcc-peep=$p dcc-floatio=true dcc-flongio=true >"$d.log" 2>&1) || { echo "BUILD FAIL $tn $m"; continue; }
        up=$(echo $app | tr a-z A-Z)
        cyc=$(cd "$d" && timeout -k 10 300 ntvcm -p -s:0 $up.COM 2>&1 | grep -i 'Z80 *cycles' | sed 's/.*: *//' | tr -dc '0-9')
        sz=$(stat -c %s "$d/$up.COM")
        echo "$app $tn $m cycles=$cyc size=$sz"
    done
done
