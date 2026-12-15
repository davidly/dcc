#!/bin/bash
# usage: asanrun.sh <mask> ; run ASAN dcc over the corpus, report sanitizer findings (jobs=4)
mask=$1
W=/home/dave/dcc-wt/s3p1
D=/home/dave/dcc-plan/probe/S3p1
export mask W D
cd $W
ls tests/*.c tests/diagnostics/*.c tests/mir-clobber/*.c | xargs -P 4 -I{} bash -c '
n=$(echo {} | tr "/" "_")
ASAN_OPTIONS=detect_leaks=0:abort_on_error=0 UBSAN_OPTIONS=print_stacktrace=1 DCC_S3P1=$mask timeout 300 $D/asan/dcc-asan -I. {} -o $D/asan/out.$n.mac > $D/asan/out.$n.o 2> $D/asan/out.$n.e
if grep -q -E "AddressSanitizer|runtime error" $D/asan/out.$n.e; then echo "SAN {}"; else rm -f $D/asan/out.$n.*; fi
'
echo finished
