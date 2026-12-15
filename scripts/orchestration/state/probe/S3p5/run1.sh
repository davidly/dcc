#!/bin/bash
# run1.sh <list> <outdir> [opts...]: compile each listed file with the s3p5 shadow compiler (counters per file)
list=$1; out=$2; shift 2
W=/home/dave/dcc-wt/s3p5
mkdir -p "$out"
export W out
export OPTS="$*"
xargs -P 4 -d '\n' -I{} bash -c '
f={}
n=$(echo "$f" | tr "/" "_")
rm -f "$out/$n.cnt"
DCC_S3P5=1 DCC_S3P5_LOG="$out/$n.cnt" timeout -k 10 120 "$W/dcc" -I"$W" $OPTS "$f" -o "$out/$n.mac" > "$out/$n.out" 2> "$out/$n.err"
echo "$? $f" >> "$out/rc.txt"
rm -f "$out/$n.mac" "$out/$n.out"
' < "$list"
