#!/bin/sh
# usage: cmpall.sh <mask...> ; ON (mask) vs OFF (base) byte compare of stdout+stderr+rc+MAC for every probe
D=/home/dave/dcc-plan/probe/S3p1
W=/home/dave/dcc-wt/s3p1
B=/home/dave/dcc-wt/s3p1-base
cd $D
mkdir -p c
for g in q2a.c q2b.c p[0-9][0-9].c; do
  f=${g%.c}
  [ -f "$g" ] || continue
  $B/dcc -I$B $f.c -o c/$f.off.mac > c/$f.off.txt 2>&1; echo "rc=$?" >> c/$f.off.txt
  grep -v '^; built with' c/$f.off.mac > c/$f.off.m 2>/dev/null
  for m in "$@"; do
    DCC_S3P1=$m $W/dcc -I$W $f.c -o c/$f.on.mac > c/$f.on.txt 2>&1; echo "rc=$?" >> c/$f.on.txt
    grep -v '^; built with' c/$f.on.mac > c/$f.on.m 2>/dev/null
    if cmp -s c/$f.off.m c/$f.on.m && cmp -s c/$f.off.txt c/$f.on.txt; then echo "same $f $m"; else echo "DIFF $f $m"; fi
  done
done
