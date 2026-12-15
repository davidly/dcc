#!/bin/bash
# usage: probe.sh file.c...   (paths to probe sources)
# For each source: build + run under ntvcm with the parent (t1-base) and the
# scratch compiler at T1_FLIP=0,1,2; print rc/output per variant and whether the
# generated .MAC differs from the parent's (first line, a timestamp, ignored).
T1=/home/dave/dcc-wt/t1
BASE=/home/dave/dcc-wt/t1-base
W=$T1/build/w-t1
mkdir -p $W $BASE/build/w-t1
for f in "$@"; do
  n=$(basename $f .c)
  N=$(echo $n | tr a-z A-Z)
  cp $f $W/$n.c
  cp $f $BASE/build/w-t1/$n.c
  for v in base f0 f1 f2; do
    if [ $v = base ]; then R=$BASE; E=""; else R=$T1; E="T1_FLIP=${v#f}"; fi
    ( cd $R && env $E timeout 120 ./dcc build/w-t1/$n.c -o build/w-t1/$n.$v.mac >build/w-t1/$n.$v.txt 2>&1 )
    ( cd $R && env $E timeout 120 ./dccmake --no-config build/w-t1/$n.c >build/w-t1/$n.$v.mk 2>&1 )
    out=$(cd $R && timeout 20 ntvcm build/$N.COM 2>&1 | tr -d '\r' | tr '\n' '|'; echo " rc=${PIPESTATUS[0]}")
    sz=$(stat -c %s $R/build/$N.COM 2>/dev/null)
    if [ $v = base ]; then same=-; else
      if diff -q <(tail -n +2 $BASE/build/w-t1/$n.base.mac) <(tail -n +2 $T1/build/w-t1/$n.$v.mac) >/dev/null; then same=same; else same=DIFF; fi
    fi
    echo "$n $v mac=$same com=$sz out=$out"
  done
done
