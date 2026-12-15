#!/bin/bash
# alternate control (base2 vs base, gate off) and ON (prototype vs base, DCC_S3P1=3) rgsplit2 runs, n rounds
cd /home/dave/dcc-plan/probe/S3p1
P=/home/dave/dcc-plan/probe/S3p1/rgsplit2.py
n=${1:-6}
for i in $(seq 1 $n); do
    s=$(date +%s)
    timeout -k 10 900 python3 $P /home/dave/dcc-wt/s3p1-base2 /home/dave/dcc-wt/s3p1-base S3p1 > rg/ctl_$i.txt 2>&1
    echo "ctl $i rc=$? wall=$(( $(date +%s) - s ))s" >> rg/loop2.txt
    s=$(date +%s)
    timeout -k 10 900 python3 $P /home/dave/dcc-wt/s3p1 /home/dave/dcc-wt/s3p1-base S3p1 --env DCC_S3P1=3 > rg/on_$i.txt 2>&1
    echo "on $i rc=$? wall=$(( $(date +%s) - s ))s" >> rg/loop2.txt
done
echo alldone >> rg/loop2.txt
