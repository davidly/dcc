#!/bin/bash
# cmp1.sh <abs-file.c> [opts...]  single-file parent-vs-P1 compare (like rg-run.sh: cwd = tree root, -I. -I<dir>)
# prints rc of each tree, whether stderr / .mac differ, and the first differing stderr lines
f=$1; shift
d=$(dirname "$f")
W=/home/dave/dcc-plan/probe/S3p7c/w-cmp1
mkdir -p "$W"
for t in base p1; do
    if [ $t = base ]; then r=/home/dave/dcc-wt/s3p7c-base; else r=${P1TREE:-/home/dave/dcc-wt/s3p7c}; fi
    (cd "$r" && timeout -k 5 120 ./dcc -I. -I"$d" "$@" "$f" -o "$W/$t.mac" > "$W/$t.out" 2> "$W/$t.err"; echo $? > "$W/$t.rc")
done
echo "rc base=$(cat $W/base.rc) p1=$(cat $W/p1.rc)"
cmp -s "$W/base.err" "$W/p1.err" && echo "err same" || { echo "err DIFFERS"; diff "$W/base.err" "$W/p1.err" | head -${DIFFN:-12}; }
cmp -s <(tail -n +2 "$W/base.mac" 2>/dev/null) <(tail -n +2 "$W/p1.mac" 2>/dev/null) && echo "mac same" || echo "mac DIFFERS ($(wc -l < $W/base.mac 2>/dev/null) vs $(wc -l < $W/p1.mac 2>/dev/null) lines)"
