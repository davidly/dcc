#!/bin/bash
# usage: tight.sh <file> <flag|-> <n>
# n compiles each of: base (gate off), prototype gate off, prototype mask 3, at -P4; prints md5 histograms of the MAC (version line removed)
f=$1; flag=$2; n=$3
[ "$flag" = "-" ] && flag=""
W=/home/dave/dcc-wt/s3p1; B=/home/dave/dcc-wt/s3p1-base
D=/home/dave/dcc-plan/probe/S3p1/tt
mkdir -p $D
export W B D f flag PRE
one() {
    tag=$1; i=$2
    case $tag in
        base) c=$B/dcc; m=0;;
        off) c=$W/dcc; m=0;;
        on) c=$W/dcc; m=3;;
    esac
    out=$D/$tag.$i.mac
    cd $W && DCC_S3P1=$m $PRE timeout 120 $c -I. $flag $f -o $out > /dev/null 2> $out.err
    rc=$?
    echo "$tag $(tail -n +2 $out | md5sum | cut -c1-10) $(stat -c %s $out) rc=$rc err=$(head -c 100 $out.err | tr '\n ' '|_')"
    rm -f $out $out.err
}
export -f one
for tag in base off on; do
    seq 1 $n | xargs -P 4 -I{} bash -c "one $tag {}" | sort | uniq -c | sed "s|^|$f $flag |"
done
