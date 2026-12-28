#!/bin/sh
# vs.sh PARENT CUR DIR [peep]: clang vs parent vs cur for every program in DIR, as a tally of result pairs
export P=$1 C=$2 Q=${4:-false} S=$(mktemp -d); trap "rm -rf $S" EXIT
ls "$3"/*.c | xargs -P 14 -I{} sh -c '
n=$(basename "$1" .c); d=$S/$n; mkdir -p $d; cp "$1" $d/K.c
clang -w -std=gnu99 -fsigned-char $d/K.c -o $d/h 2>/dev/null && $d/h > $d/x || { echo "CLANG - $n"; exit; }
r=; for w in $P $C; do (cd $w; ./dccmake dcc-input=$d/K.c dcc-output=T dcc-build-dir=$d/t dcc-peep=$Q dcc-stack-check=false dcc-stack-bytes=2048 dcc-flongio=true ntvcm-tool=ntvcm >/dev/null 2>&1) && (cd $d/t; timeout 20 ntvcm -s:0 T.COM | tr -d "\r" > ../y; cmp -s ../x ../y && echo ok || echo WRONG) || echo rejected; rm -rf $d/t; done > $d/r
echo "$(paste -sd" " $d/r) $n"; rm -rf $d' _ {} > $S/all; awk -v ALLF=$S/all '{k[$1" "$2]++; e[$1" "$2]=$3} END{if (ENVIRON["ALL"]) while ((getline l < ALLF) > 0) print l; for(i in k) print k[i], "parent/cur:", i, "e.g.", e[i]}' $S/all
