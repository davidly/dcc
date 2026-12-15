#!/bin/sh
# cmp.sh file.c [flags...]: new vs base .MAC (ignoring the version line), audit on and off
f=$1; shift
N=/home/dave/dcc-wt/s2e1/dcc
B=/home/dave/dcc-wt/s2e1-base/dcc
d=$(dirname "$(readlink -f "$f")")
mkdir -p "$d/n" "$d/b" "$d/a"
b=$(basename "$f" .c)
$B "$@" -S "$f" -o "$d/b/$b.mac" 2>"$d/b/$b.err"; rb=$?
$N "$@" -S "$f" -o "$d/n/$b.mac" 2>"$d/n/$b.err"; rn=$?
DCC_BIND_AUDIT=1 $N "$@" -S "$f" -o "$d/a/$b.mac" 2>"$d/a/$b.err"; ra=$?
[ $rb = $rn ] && [ $rb = $ra ] || echo "RC base=$rb new=$rn audit=$ra $f $*"
tail -n +2 "$d/b/$b.mac" > "$d/b/$b.t"; tail -n +2 "$d/n/$b.mac" > "$d/n/$b.t"; tail -n +2 "$d/a/$b.mac" > "$d/a/$b.t"
cmp -s "$d/b/$b.t" "$d/n/$b.t" || echo "DIFF new $f $*"
cmp -s "$d/b/$b.t" "$d/a/$b.t" || echo "DIFF audit $f $*"
cmp -s "$d/b/$b.err" "$d/n/$b.err" || echo "ERRDIFF new $f $*"
cmp -s "$d/b/$b.err" "$d/a/$b.err" || echo "ERRDIFF audit $f $*"
grep -h "internal error\|differ at" "$d/a/$b.err" "$d/n/$b.err" | head -2
