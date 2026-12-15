#!/bin/bash
# usage: rgkeep.sh <mask> <outdir> ; local-only RG clone that KEEPS the files of a differing task (jobs=4)
mask=$1; out=$2
W=/home/dave/dcc-wt/s3p1; B=/home/dave/dcc-wt/s3p1-base
rm -rf "$out"; mkdir -p "$out"
out=$(readlink -f "$out")
cd $W
modes="plain: g:-g gline:-gline stk:-fstack-check nonarrow:-fno-narrow"
ls tests/*.c tests/diagnostics/*.c tests/mir-clobber/*.c | grep -v tcapblk | while read -r f; do
    for spec in $modes; do echo "$f|$spec"; done
done > "$out/tasks"
export W B mask out
xargs -P 2 -d '\n' -I{} bash -c '
f=${1%%|*}; spec=${1#*|}
tag=${spec%%:*}; opt=${spec#*:}
n=$(echo "$f" | tr "/" "_")
cd $W
for w in parent cur; do
    (
    if [ $w = parent ]; then c=$B/dcc; else c=$W/dcc; fi
    DCC_S3P1=$mask timeout 120 "$c" -I. $opt "$f" -o "$out/$n.$tag.$w.mac" > "$out/$n.$tag.$w.out" 2> "$out/$n.$tag.$w.err"
    echo $? > "$out/$n.$tag.$w.rc"
    ) &
done
wait
if ! cmp -s <(tail -n +2 "$out/$n.$tag.parent.mac" 2>/dev/null) <(tail -n +2 "$out/$n.$tag.cur.mac" 2>/dev/null); then echo "DIFF $f $tag mac"; else rm -f "$out/$n.$tag."*; fi
' _ {} < "$out/tasks"
echo finished
