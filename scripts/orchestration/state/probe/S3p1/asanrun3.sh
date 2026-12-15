#!/bin/bash
# usage: asanrun3.sh <verify:0|1> ; ASan+UBSan dcc over the cr2 replay shapes and mutants (jobs=4)
V=$1
W=/home/dave/dcc-wt/s3p1
D=/home/dave/dcc-plan/probe/S3p1
export V W D
mkdir -p $D/asan/p$V
cd $W
(ls $D/cr2/*.c $D/cr2/m6/*.c $D/cr2/rjm/*.c $D/cr2/sh/*.c $D/rw3/*.c) | xargs -P 4 -I{} bash -c '
n=$(echo {} | tr "/" "_")
if [ "$V" = 1 ]; then export DCC_S3P1_VERIFY=1; fi
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 timeout 300 $D/asan/dcc -I. {} -o $D/asan/p$V/$n.mac > $D/asan/p$V/$n.o 2> $D/asan/p$V/$n.e
rc=$?
if grep -q -E "AddressSanitizer|runtime error" $D/asan/p$V/$n.e; then echo "SAN rc=$rc {}"; else rm -f $D/asan/p$V/$n.*; fi
if [ $rc = 134 ]; then echo "ABORT {}"; fi
'
echo finished
