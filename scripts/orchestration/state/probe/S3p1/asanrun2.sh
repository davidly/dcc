#!/bin/bash
# usage: asanrun2.sh <verify:0|1> ; ASan+UBSan dcc over tests + new shapes + cr/sg5 (jobs=4)
V=$1
W=/home/dave/dcc-wt/s3p1
D=/home/dave/dcc-plan/probe/S3p1
export V W D
mkdir -p $D/asan/o$V
cd $W
(ls tests/*.c; ls $D/cr/sg5/*.c; ls $D/rw/*.c $D/cr/*.c) | xargs -P 4 -I{} bash -c '
n=$(echo {} | tr "/" "_")
if [ "$V" = 1 ]; then export DCC_S3P1_VERIFY=1; fi
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 timeout 300 $D/asan/dcc -I. {} -o $D/asan/o$V/$n.mac > $D/asan/o$V/$n.o 2> $D/asan/o$V/$n.e
rc=$?
if grep -q -E "AddressSanitizer|runtime error" $D/asan/o$V/$n.e; then echo "SAN rc=$rc {}"; else rm -f $D/asan/o$V/$n.*; fi
if [ $rc = 134 ]; then echo "ABORT {}"; fi
'
echo finished
