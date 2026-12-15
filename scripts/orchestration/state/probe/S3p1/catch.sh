#!/bin/bash
# usage: catch.sh <dcc> <file> <flag|-> <n> : run n compiles under MALLOC_PERTURB_/setarch -R, save the first failing stderr/rc
c=$1; f=$2; flag=$3; n=$4
[ "$flag" = "-" ] && flag=""
D=/home/dave/dcc-plan/probe/S3p1/catch
mkdir -p $D
cd /home/dave/dcc-wt/s3p1
ref=$(DCC_S3P1=0 $c -I. $flag $f -o $D/ref.mac >/dev/null 2>&1; tail -n +2 $D/ref.mac | md5sum | cut -c1-10)
bad=0
for i in $(seq 1 $n); do
    env MALLOC_PERTURB_=165 setarch -R timeout 120 $c -I. $flag $f -o $D/t.mac > $D/t.out 2> $D/t.err
    rc=$?
    m=$(tail -n +2 $D/t.mac 2>/dev/null | md5sum | cut -c1-10)
    if [ "$m" != "$ref" ]; then
        bad=$((bad+1))
        if [ $bad = 1 ]; then cp $D/t.err $D/first.err; cp $D/t.out $D/first.out; cp $D/t.mac $D/first.mac; echo "first bad at $i rc=$rc" ; fi
    fi
done
echo "$f $flag bad=$bad/$n"
