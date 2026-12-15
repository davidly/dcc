#!/bin/bash
# rg.sh file.c : compares parent and current raw .MAC for several flag sets
f=$1; W=/home/dave/dcc-wt/s2b; d=$(mktemp -d -p /home/dave/dcc-plan/probe/S2b/out)
cd $W
for fl in "" "-g" "-gline" "-fno-narrow" "-fstack-check"; do
  ./build/dcc-parent $fl "$f" -o $d/p.mac >$d/p.err 2>&1; pr=$?
  ./dcc $fl "$f" -o $d/c.mac >$d/c.err 2>&1; cr=$?
  if [ $pr != $cr ] || ! cmp -s <(tail -n +2 $d/p.mac) <(tail -n +2 $d/c.mac) || ! cmp -s $d/p.err $d/c.err; then
    # tstdc embeds __TIME__/__DATE__
    if [ "$(basename $f)" = tstdc.c ] && [ $pr = $cr ] && diff <(grep -v -i 'time\|date\|[0-9][0-9]:[0-9][0-9]:[0-9][0-9]' $d/p.mac) <(grep -v -i 'time\|date\|[0-9][0-9]:[0-9][0-9]:[0-9][0-9]' $d/c.mac) >/dev/null; then echo "TIME $f [$fl]"; else echo "DIFF $f [$fl]"; fi
  else echo "SAME"; fi
done
rm -rf $d
