#!/bin/bash
# dd-all.sh <listfile> [--differ|""]: run occdd.py on every mutant of the list (3 in parallel); logs w-dd/ddX-<name>.log
list=$1; mode=$2
H=/home/dave/dcc-plan/probe/S3p7c
run1() {
    f=$1; mode=$2; H=/home/dave/dcc-plan/probe/S3p7c
    n=$(basename "$f" .c)
    timeout -k 10 1200 python3 $H/occdd.py "$f" $H/w-dd/ddX-$n $mode > $H/w-dd/ddX-$n.log 2>&1
    echo "$n: $(grep -c '^KEEP' $H/w-dd/ddX-$n.log) wraps: $(grep '^KEEP' $H/w-dd/ddX-$n.log | tr '\n' ';' | cut -c1-200)"
}
export -f run1
xargs -P 3 -I{} bash -c 'run1 {} '"$mode" < "$list"
