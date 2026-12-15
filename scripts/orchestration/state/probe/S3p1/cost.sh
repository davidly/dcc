#!/bin/bash
# cost.sh <file.c> [opts]: best-of-5 user+sys time (s) and max RSS (kB) for parent and current compiler
f=$1; shift
P=/home/dave/dcc-wt/s3p1-base; C=/home/dave/dcc-wt/s3p1
O=/home/dave/dcc-plan/probe/S3p1/cost.out
for w in $P $C; do
    best=999999; rss=0
    for i in 1 2 3 4 5; do
        r=$( { /usr/bin/time -f "%U %S %M" timeout -k 5 300 $w/dcc -I$w "$@" $f -o $O > /dev/null 2>/dev/null; } 2>&1 | tail -1)
        set -- "$@"
        t=$(echo "$r" | awk '{printf "%d", ($1+$2)*1000}')
        m=$(echo "$r" | awk '{print $3}')
        [ "$t" -lt "$best" ] && best=$t
        rss=$m
    done
    echo "$(basename $w) $(basename $f) $* ms=$best rss=$rss"
done
