#!/bin/bash
# usage: rgloop.sh ; alternate mask 0 / mask 3 local differential runs, log DIFF lines
cd /home/dave/dcc-plan/probe/S3p1
for i in 1 2 3; do
  for m in 0 3; do
    bash rgkeep.sh $m rkl_${m}_$i > rg/rkl_${m}_$i.txt 2>&1
  done
done
echo alldone > rg/rkl_done.txt
