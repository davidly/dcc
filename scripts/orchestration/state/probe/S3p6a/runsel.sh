#!/bin/sh
cd /home/dave/dcc-plan/probe/S3p6a || exit 2
for s in 1 2 12 16 32 64; do
  timeout -k 10 1500 python3 /home/dave/dcc-plan/bin/rgsplit.py /home/dave/dcc-wt/s3p6a /home/dave/dcc-wt/s3p6a-base S3p6a0b-s$s --env DCC_S6A=143 --env DCC_S6A_SEL=$s --extra /home/dave/dcc-plan/probe/S3p1/cr --extra /home/dave/dcc-plan/probe/S3p1/cr2 --extra /home/dave/dcc-plan/probe/S3p1/cr3 --extra /home/dave/dcc-plan/probe/S3p3a/cr --modes "plain: gline:-gline nonarrow:-fno-narrow" > rgS$s.log 2>&1
  echo "sel=$s rc=$?" >> runsel.out
done
echo done >> runsel.out
