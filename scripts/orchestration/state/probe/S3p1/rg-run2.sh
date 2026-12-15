#!/bin/bash
# rg-run2.sh: rg-run.sh plus evidence capture. Same arguments:
#   rg-run2.sh <cur-repo> <parent-dcc> <cur-dcc> <outdir> <listfile> <jobs> <modes...>
# On any difference the pair of outputs is kept in $HOME/dcc-keep-s3p1/<host>-<epoch>-<task>/ and the log gets
# `EVID` lines: host, date, load, df of /tmp and the work dir, rc/size/md5 of both sides, the first lines of
# `diff` of the MACs (version line removed) and the `cmp` offset against the size.
repo=$1; parent=$2; cur=$3; out=$4; list=$5; jobs=$6
shift 6
modes=${*:-"plain: g:-g gline:-gline stk:-fstack-check nonarrow:-fno-narrow"}
list=$(readlink -f "$list")
rm -rf "$out"; mkdir -p "$out"
out=$(readlink -f "$out")
cd "$repo" || exit 2
keep=$HOME/dcc-keep-s3p1
mkdir -p "$keep"
while read -r f; do
    for spec in $modes; do echo "$f|$spec"; done
done < "$list" > "$out/tasks"
export keep
xargs -P "$jobs" -d '\n' -I{} bash -c '
f=${1%%|*}; spec=${1#*|}; parent=$2; cur=$3; out=$4
tag=${spec%%:*}; opt=${spec#*:}
n=$(echo "$f" | tr "/" "_")
t0=$(date +%s%N)
for w in parent cur; do
    (
    if [ $w = parent ]; then c=$parent; else c=$cur; fi
    timeout 120 "$c" -I. $opt "$f" -o "$out/$n.$tag.$w.mac" > "$out/$n.$tag.$w.out" 2> "$out/$n.$tag.$w.err"
    echo $? > "$out/$n.$tag.$w.rc"
    ) &
done
wait
bad=0
cmp -s <(tail -n +2 "$out/$n.$tag.parent.mac" 2>/dev/null) <(tail -n +2 "$out/$n.$tag.cur.mac" 2>/dev/null) || { echo "DIFF $f $tag mac"; bad=1; }
for e in out err rc; do
    cmp -s "$out/$n.$tag.parent.$e" "$out/$n.$tag.cur.$e" || { echo "DIFF $f $tag $e"; bad=1; }
done
if [ $bad = 1 ]; then
    d=$keep/$(hostname -s)-$(date +%s)-$n.$tag
    mkdir -p "$d"
    cp "$out/$n.$tag."* "$d/"
    {
    echo "EVID $f $tag host=$(hostname -s) date=$(date +%T) load=$(cut -d" " -f1-3 /proc/loadavg) keep=$d"
    echo "EVID df: $(df -h /tmp "$out" | tail -n +2 | tr -s " " | tr "\n" ";")"
    for w in parent cur; do
        echo "EVID $w rc=$(cat $out/$n.$tag.$w.rc) mac=$(stat -c %s $out/$n.$tag.$w.mac) out=$(stat -c %s $out/$n.$tag.$w.out) err=$(stat -c %s $out/$n.$tag.$w.err) md5=$(md5sum < $out/$n.$tag.$w.mac | cut -c1-12) lines=$(wc -l < $out/$n.$tag.$w.mac)"
    done
    echo "EVID cmp: $(cmp <(tail -n +2 $out/$n.$tag.parent.mac) <(tail -n +2 $out/$n.$tag.cur.mac) 2>&1 | head -1)"
    diff <(tail -n +2 $out/$n.$tag.parent.mac) <(tail -n +2 $out/$n.$tag.cur.mac) | head -40 | sed "s/^/EVID | /"
    } 2>&1
fi
rm -f "$out/$n.$tag."*
echo "TIME $(( ($(date +%s%N) - t0) / 1000000 )) $f $tag"
' _ {} "$parent" "$cur" "$out" < "$out/tasks"
for spec in $modes; do echo "done ${spec%%:*}"; done
