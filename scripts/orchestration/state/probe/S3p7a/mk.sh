#!/bin/sh
# mk.sh <wt> <file.c> <outdir> [peep|nopeep] : compile with dccmake, keep T.MAC in outdir
wt=$1; f=$(readlink -f "$2"); o=$(readlink -f "$3"); p=${4:-peep}
mkdir -p "$o"
cd "$wt" || exit 2
./dccmake dcc-input="$f" dcc-output=T dcc-build-dir="$o" dcc-peep=$( [ "$p" = peep ] && echo true || echo false ) dcc-stack-check=false dcc-stack-bytes=4096 dcc-floatio=true dcc-flongio=true >"$o/mk.log" 2>&1 || { tail -5 "$o/mk.log"; exit 1; }
ls "$o" | head -20 >/dev/null
