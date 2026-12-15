#!/bin/sh
# g20.sh <tag> [ENV=V ...]: compile the 20 G apps (perf config) on s3p7f-par and s3p7f-flip with the given env, write
# q1/<app>-par<tag>.mac / -flip<tag>.mac (+ .s7f reports), print per app the S7F accept tallies and the functions that
# still differ from the ORIGINAL parent output (q1/<app>-par.mac). Diagnostic, sequential, single-file compiles.
here=$(dirname "$(readlink -f "$0")")
tag=$1; shift
Q="$here/q1"
F="-fstack-check -ffloatio -flongio"
cd /home/dave/dcc-wt/s3p7f-par || exit 2
for a in tblkhide tcmpval tswblk tgenedge tforhome tldhexx tfixptr tblkptr tc99scpe tblktern tregdecl tpostcmp terrno \
         tenumshd tfuzzcl6 tblkpv tblkcnv tfuzzscp tblkword tshlcnt; do
    for t in par flip; do
        env "$@" DCC_S7F_REPORT=${DCC_S7F_REPORT:-1} timeout -k 10 120 /home/dave/dcc-wt/s3p7f-$t/dcc $F -I. tests/$a.c \
            -o "$Q/$a-$t$tag.mac" 2> "$Q/$a-$t$tag.s7f"
        acc=$(grep -c 'result=1' "$Q/$a-$t$tag.s7f")
        rej=$(grep 'result=0' "$Q/$a-$t$tag.s7f" | sed 's/.*reason=//' | sort | uniq -c | tr -s ' ' | tr '\n' ',')
        echo "== $a $t acc=$acc rej=$rej"
        python3 ~/dcc-plan/probe/S3p7e/fsz.py "$Q/$a-par.mac" "$Q/$a-$t$tag.mac" | sed 's/^/   /'
    done
done
