#!/bin/bash
# usage: imgcorp.sh <mask> <outdir> : run the prototype over tests/*.c (plain) with image diff logging, jobs 2
mask=$1; out=$2
W=/home/dave/dcc-wt/s3p1
mkdir -p "$out"; out=$(readlink -f "$out")
export W mask out
cd $W
ls tests/*.c tests/diagnostics/*.c tests/mir-clobber/*.c | grep -v tcapblk | xargs -P 2 -I{} bash -c '
n=$(echo {} | tr "/" "_")
DCC_S3P1=$mask DCC_S3P1_LOG=$out/$n.log timeout 120 $W/dcc -I. {} -o $out/x.$n.mac > /dev/null 2>&1
rm -f $out/x.$n.mac
'
echo finished
