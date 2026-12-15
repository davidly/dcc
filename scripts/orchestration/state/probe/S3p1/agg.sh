#!/bin/bash
# agg.sh <opts...>: total user+sys seconds to compile every tests/*.c serially with the parent and the current compiler,
# interleaved over 3 rounds (the minimum per compiler is reported)
P=/home/dave/dcc-wt/s3p1-base; C=/home/dave/dcc-wt/s3p1
D=/home/dave/dcc-plan/probe/S3p1
cd $C/tests || exit 2
declare -A best
for round in 1 2 3; do
    for w in $P $C; do
        /usr/bin/time -o $D/agg.time -f "%U %S" bash -c 'for f in *.c; do timeout -k 5 60 '$w'/dcc -I'$w' '"$*"' $f -o '$D'/agg.out > /dev/null 2>&1; done'
        t=$(awk '{printf "%d", ($1+$2)*1000}' $D/agg.time)
        k=$(basename $w)
        if [ -z "${best[$k]}" ] || [ "$t" -lt "${best[$k]}" ]; then best[$k]=$t; fi
        echo "round $round $k ms=$t"
    done
done
echo "BEST $* parent=${best[s3p1-base]} cur=${best[s3p1]}"
