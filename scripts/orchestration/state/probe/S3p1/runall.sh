#!/bin/sh
# usage: runall.sh <mask> ; runs every probe, prints per-ctx U totals
D=/home/dave/dcc-plan/probe/S3p1
m=${1:-31}
cd $D
for f in q2a q2b p02 p03 p04 p05 p06 p07 p08 p09 p10 p11 p12 p13 p14 p15 p16 p17 p18 p19 p20 p21 p22 p23 p24 p25 p26 p27 p28; do
  [ -f $f.c ] || continue
  sh run.sh $f.c $m > /dev/null 2>&1
done
cat L/*.$m.txt | grep '^U ' | awk '{k=$2" "$3; c[k]+=$NF} END{for(k in c) print k, c[k]}' | sort
