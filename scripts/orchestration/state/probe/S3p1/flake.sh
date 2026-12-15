#!/bin/sh
# usage: flake.sh <compiler-dir> <n> <tag> [DCC_S3P1 mask] ; compile tests/tretnar.c n times, 4 at a time, count distinct MACs
D=/home/dave/dcc-plan/probe/S3p1/fl
W=$1; n=$2; tag=$3; mask=$4
mkdir -p $D
rm -f $D/$tag.*
one() {
  i=$1
  if [ -n "$mask" ]; then export DCC_S3P1=$mask; fi
  (cd $W && ./dcc $FLAGS -I. tests/${FILE:-tretnar}.c -o $D/$tag.$i.mac >/dev/null 2>&1)
  grep -v '^; built' $D/$tag.$i.mac | md5sum | cut -c1-12 > $D/$tag.$i.sum
  rm -f $D/$tag.$i.mac
}
i=0
while [ $i -lt $n ]; do
  j=0
  while [ $j -lt 4 ] && [ $i -lt $n ]; do
    one $i &
    i=$((i+1)); j=$((j+1))
  done
  wait
done
cat $D/$tag.*.sum | sort | uniq -c
