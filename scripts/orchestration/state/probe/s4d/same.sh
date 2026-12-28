#!/bin/sh
# same.sh CUR PARENT DIR [opts]: count programs whose .mac or diagnostics differ
C=$1; P=$2; X=$3; shift 3; export C P O="$*"; T=$(mktemp -d); export T; trap "rm -rf $T" EXIT
ls "$X"/*.c | xargs -P 14 -I{} sh -c 'b=$(basename "$1" .c); (cd $P; ./dcc $O "$1" -o $T/$b.p >$T/$b.pe 2>&1); cp $T/$b.p $T/$b.pp 2>/dev/null; (cd $C; ./dcc $O "$1" -o $T/$b.p >$T/$b.ce 2>&1); if [ -f $T/$b.pp ]; then diff -q -I "^; .*[vV]4\.0\.0" $T/$b.p $T/$b.pp >/dev/null || echo "MAC $b"; fi; cmp -s $T/$b.pe $T/$b.ce || echo "ERR $b"' _ {} > $T/r
echo "$X [$O]: $(ls "$X"/*.c | wc -l) files, $(wc -l < $T/r) differ"; head -400 $T/r
