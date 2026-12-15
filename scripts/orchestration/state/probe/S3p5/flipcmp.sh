#!/bin/bash
# flipcmp.sh <list> <outdir> [opts...]: compile each file with the base compiler and the flipped s3p5 compiler
# (DCC_S3P5=3), report the files whose raw MAC (minus the version line), stdout, stderr or rc differ.
list=$1; out=$2; shift 2
W=/home/dave/dcc-wt/s3p5
B=/home/dave/dcc-wt/s3p5-base
mkdir -p "$out"
export W B out FLIPENV
export OPTS="$*"
rm -f "$out/diff.txt"
xargs -P 4 -d '\n' -I{} bash -c '
f={}
n=$(echo "$f" | tr "/" "_")
timeout -k 10 120 "$B/dcc" -I"$B" $OPTS "$f" -o "$out/$n.a" > "$out/$n.ao" 2> "$out/$n.ae"; ra=$?
env ${FLIPENV:-DCC_S3P5=3} timeout -k 10 120 "$W/dcc" -I"$W" $OPTS "$f" -o "$out/$n.b" > "$out/$n.bo" 2> "$out/$n.be"; rb=$?
grep -v "^; built with dcc" "$out/$n.a" > "$out/$n.a2" 2>/dev/null
grep -v "^; built with dcc" "$out/$n.b" > "$out/$n.b2" 2>/dev/null
if [ $ra != $rb ] || ! cmp -s "$out/$n.a2" "$out/$n.b2" || ! cmp -s "$out/$n.ae" "$out/$n.be" || ! cmp -s "$out/$n.ao" "$out/$n.bo"; then
  echo "DIFF $ra $rb $f" >> "$out/diff.txt"
fi
echo "$ra $f" >> "$out/rc.txt"
rm -f "$out/$n.a" "$out/$n.b" "$out/$n.a2" "$out/$n.b2" "$out/$n.ao" "$out/$n.bo" "$out/$n.ae" "$out/$n.be"
' < "$list"
echo "done $(wc -l < "$out/rc.txt") files, $(wc -l < "$out/diff.txt" 2>/dev/null || echo 0) differ"
