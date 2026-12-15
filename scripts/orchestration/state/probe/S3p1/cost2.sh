#!/bin/bash
# cost.sh <file.c> [opts]: best-of-5 user+sys time (ms) and max RSS (kB) for parent and current compiler
f=$1; shift
P=/home/dave/dcc-wt/s3p1-base; C=/home/dave/dcc-wt/s3p1
D=/home/dave/dcc-plan/probe/S3p1
for w in $P $C; do
    best=999999; rss=0; rc=0
    for i in 1 2 3 4 5; do
        /usr/bin/time -o $D/cost.time -f "%U %S %M" timeout -k 5 300 $w/dcc -I$w "$@" $f -o $D/cost.out > /dev/null 2>&1
        rc=$?
        t=$(awk '{printf "%d", ($1+$2)*1000}' $D/cost.time)
        rss=$(awk '{print $3}' $D/cost.time)
        [ "$t" -lt "$best" ] && best=$t
    done
    echo "$(basename $w) $(basename $f) $* ms=$best rss=$rss rc=$rc"
done
