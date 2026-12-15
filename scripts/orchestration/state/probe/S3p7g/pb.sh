#!/bin/sh
# pb.sh <app> [tree-suffix ...]: build tests/<app>.c on s3p7g-<tree> (default: par flip) in peep and nopeep with the
# runall perf configuration (DCC_FORCE_STACK_CHECK=1, floatio/longio), run it under ntvcm -p, and print cycles and COM
# size. Output dirs: b/<tree>-<app>-<mode>/ (keeps <APP>.MAC; the peep .MAC is post-dccpeep).
here=$(dirname "$(readlink -f "$0")")
app=$1; shift
trees=${*:-par flip}
for t in $trees; do
    for m in peep nopeep; do
        d="$here/b/$t-$app-$m"
        rm -rf "$d"
        p=false; [ $m = peep ] && p=true
        (cd /home/dave/dcc-wt/s3p7g-$t && DCC_FORCE_STACK_CHECK=1 timeout -k 10 120 ./dccmake dcc-input=tests/$app.c \
            dcc-output=$app dcc-build-dir="$d" dcc-peep=$p dcc-floatio=true dcc-flongio=true >"$d.log" 2>&1) || { echo "BUILD FAIL $t $m"; continue; }
        up=$(echo $app | tr a-z A-Z)
        cyc=$(cd "$d" && timeout -k 10 300 ntvcm -p -s:0 $up.COM 2>&1 | grep -i 'Z80 *cycles' | tr -dc '0-9')
        sz=$(stat -c %s "$d/$up.COM")
        echo "$app $t $m cycles=$cyc size=$sz"
    done
done
