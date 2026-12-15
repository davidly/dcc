#!/bin/bash
# usage: pair.sh <file-in-tests> <flags|-> <n> <mask> ; mimic rg-run: parent and cur compile concurrently, 4 pairs at a time
D=/home/dave/dcc-plan/probe/S3p1/fl
W=/home/dave/dcc-wt/s3p1; B=/home/dave/dcc-wt/s3p1-base
f=$1; flags=$2; n=$3; mask=$4
[ "$flags" = "-" ] && flags=""
mkdir -p $D/pair; rm -f $D/pair/$f.*
export f flags mask W B D
seq 1 $n | xargs -P 4 -I{} bash -c '
i={}
cd $W
(cd $B && ./dcc -I. $flags tests/$f.c -o $D/pair/$f.$i.p.mac >/dev/null 2>&1) &
(DCC_S3P1=$mask ./dcc -I. $flags tests/$f.c -o $D/pair/$f.$i.c.mac >/dev/null 2>&1) &
wait
if ! cmp -s <(tail -n +2 $D/pair/$f.$i.p.mac) <(tail -n +2 $D/pair/$f.$i.c.mac); then echo "DIFF $f $i"; else rm -f $D/pair/$f.$i.p.mac $D/pair/$f.$i.c.mac; fi
'
echo finished $f
