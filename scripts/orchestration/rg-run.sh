#!/bin/bash
# rg-run.sh <cur-repo> <parent-dcc> <cur-dcc> <outdir> <listfile> <jobs> <modes...>
# One host's share of the RG check (see rgsplit.py; derived from probe/S2a/rg.sh): compiles every file of <listfile>
# (paths relative to <cur-repo>) with the parent and the current compiler in each mode (tag:option) and compares the raw
# .MAC (minus the version line), stdout, stderr and rc. Prints `DIFF <file> <tag> <mac|out|err|rc>` per difference and
# `done <tag>` after each mode, plus a `TIME <ms> <file> <tag>` line per task (both compilers and the comparison) that
# rgsplit.py uses to measure host speed and to spot very slow files.
# A mode is `tag:options` or `tag:options@NAME=V[,NAME=V...]`: the part after `@` is exported to BOTH compilers of that
# mode only (`env` in front of the compiler; the global --env of rgsplit.py reaches every mode through the environment).
# Environment switches (default off, no cost then): RG_LEAK=1 prints `LEAK <file> <tag>` when the current .mac holds more
# internal-name leaks (`#d<digit>`) than the parent's; RG_STATS=1 prints `STAT <file> <tag> <parent_lines> <cur_lines>
# <parent_rc> <cur_rc>` per task (line counts of the raw .mac, 0 when no file was written).
# `rg-run.sh --leak-test <parent.mac> <cur.mac>` prints `LEAK` or `ok` for two files (the scanner, for self tests).
leak_n() { grep -o '#d[0-9]' "$1" 2>/dev/null | wc -l; }
leak_verdict() { [ "$(leak_n "$2")" -gt "$(leak_n "$1")" ] && echo LEAK || echo ok; }
if [ "$1" = --leak-test ]; then leak_verdict "$2" "$3"; exit 0; fi
export -f leak_n leak_verdict
repo=$1; parent=$2; cur=$3; out=$4; list=$5; jobs=$6
shift 6
modes=${*:-"plain: g:-g gline:-gline stk:-fstack-check nonarrow:-fno-narrow"}
list=$(readlink -f "$list")
rm -rf "$out"; mkdir -p "$out"
out=$(readlink -f "$out")
cd "$repo" || exit 2
# one pool over every (file, mode) task, a file's modes adjacent: a straggler file (tests/tcapblk.c -gline takes a minute
# per compiler) runs its modes side by side, and the two compilers of a task run concurrently
while read -r f; do
    for spec in $modes; do echo "$f|$spec"; done
done < "$list" > "$out/tasks"
xargs -P "$jobs" -d '\n' -I{} bash -c '
f=${1%%|*}; spec=${1#*|}; parent=$2; cur=$3; out=$4
tag=${spec%%:*}; opt=${spec#*:}; pre=()
case $opt in *@*) IFS=, read -ra menv <<< "${opt#*@}"; opt=${opt%%@*}; pre=(env "${menv[@]}");; esac
n=$(echo "$f" | tr "/" "_")
inc=""; case "$f" in /*) inc="-I ${f%/*}";; esac
t0=$(date +%s%N)
for w in parent cur; do
    (
    if [ $w = parent ]; then c=$parent; else c=$cur; fi
    "${pre[@]}" timeout 120 "$c" -I. $inc $opt "$f" -o "$out/$n.$tag.$w.mac" > "$out/$n.$tag.$w.out" 2> "$out/$n.$tag.$w.err"
    echo $? > "$out/$n.$tag.$w.rc"
    ) &
done
wait
cmp -s <(tail -n +2 "$out/$n.$tag.parent.mac" 2>/dev/null) <(tail -n +2 "$out/$n.$tag.cur.mac" 2>/dev/null) || echo "DIFF $f $tag mac"
for e in out err rc; do
    cmp -s "$out/$n.$tag.parent.$e" "$out/$n.$tag.cur.$e" || echo "DIFF $f $tag $e"
done
if [ -n "$RG_LEAK$RG_STATS" ]; then
    pm="$out/$n.$tag.parent.mac"; cm="$out/$n.$tag.cur.mac"
    [ -n "$RG_LEAK" ] && [ "$(leak_verdict "$pm" "$cm")" = LEAK ] && echo "LEAK $f $tag"
    [ -n "$RG_STATS" ] && echo "STAT $f $tag $(cat "$pm" 2>/dev/null | wc -l) $(cat "$cm" 2>/dev/null | wc -l) $(cat "$out/$n.$tag.parent.rc") $(cat "$out/$n.$tag.cur.rc")"
fi
rm -f "$out/$n.$tag."*
echo "TIME $(( ($(date +%s%N) - t0) / 1000000 )) $f $tag"
' _ {} "$parent" "$cur" "$out" < "$out/tasks"
for spec in $modes; do echo "done ${spec%%:*}"; done
