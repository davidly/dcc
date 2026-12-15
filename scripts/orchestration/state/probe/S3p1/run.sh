#!/bin/sh
# usage: run.sh <probe.c> <mask> [extra env NAME=VAL ...]; log in L/<probe>.<mask>.txt
D=/home/dave/dcc-plan/probe/S3p1
W=${S3P1_WT:-/home/dave/dcc-wt/s3p1}
f=$1; m=$2; shift 2
b=$(basename "$f" .c)
mkdir -p "$D/L" "$D/o"
rm -f "$D/L/$b.$m.txt"
env DCC_S3P1="$m" DCC_S3P1_LOG="$D/L/$b.$m.txt" "$@" timeout -k 5 120 "$W/dcc" -I"$W" "$D/$f" -o "$D/o/$b.$m.mac"
echo "rc=$? log=$D/L/$b.$m.txt"
