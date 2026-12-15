#!/bin/bash
# rg.sh <repo> <parent-dcc> <current-dcc> <outdir> [modes]: raw .MAC (minus the version line), stdout, stderr and rc of
# parent vs current over tests/*.c, tests/diagnostics, tests/mir-clobber. modes: space list of tag:option (default all five).
repo=$1; parent=$2; cur=$3; out=$4
shift 4
modes=${*:-"plain: g:-g gline:-gline stk:-fstack-check nonarrow:-fno-narrow"}
rm -rf "$out"; mkdir -p "$out"
cd "$repo" || exit 2
ls tests/*.c tests/diagnostics/*.c tests/mir-clobber/*.c > "$out/list"
for spec in $modes; do
    tag=${spec%%:*}; opt=${spec#*:}
    xargs -P 14 -I{} bash -c '
f=$1; parent=$2; cur=$3; out=$4; opt=$5; tag=$6
n=$(echo "$f" | tr "/" "_")
for w in parent cur; do
    if [ $w = parent ]; then c=$parent; else c=$cur; fi
    timeout 120 "$c" -I. $opt "$f" -o "$out/$n.$tag.$w.mac" > "$out/$n.$tag.$w.out" 2> "$out/$n.$tag.$w.err"
    echo $? > "$out/$n.$tag.$w.rc"
done
cmp -s <(tail -n +2 "$out/$n.$tag.parent.mac" 2>/dev/null) <(tail -n +2 "$out/$n.$tag.cur.mac" 2>/dev/null) || echo "DIFF $f $tag mac"
for e in out err rc; do
    cmp -s "$out/$n.$tag.parent.$e" "$out/$n.$tag.cur.$e" || echo "DIFF $f $tag $e"
done
rm -f "$out/$n.$tag."*
' _ {} "$parent" "$cur" "$out" "$opt" "$tag" < "$out/list"
    echo "done $tag"
done
