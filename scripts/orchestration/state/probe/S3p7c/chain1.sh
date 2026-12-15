#!/bin/bash
# chain1.sh: after prove.py has finished, run the remaining S3p7c1 proofs one after the other (all through the splitters)
H=/home/dave/dcc-plan/probe/S3p7c
B=/home/dave/dcc-plan/bin
CUR=/home/dave/dcc-wt/s3p7c1
PAR=/home/dave/dcc-wt/s3p7c1-base
while ! grep -q '^exit=' $H/prove-s3p7c1.log; do sleep 20; done
cd $H
timeout -k 60 7200 python3 $B/rgsplit.py $CUR $PAR S3p7c1-rgs \
    --extra $H/../S3p1/cr --extra $H/../S3p1/cr2 --extra $H/../S3p1/cr3 --extra $H/../S3p1/cr4 \
    --extra $H/../S3p3a/cr --extra $H/../S3p6a/cr --extra $H/mut --extra $H/neg \
    --modes "plain: g:-g gline:-gline stk:-fstack-check nonarrow:-fno-narrow c:-c" --stats --leak-check > rg-s3p7c1.log 2>&1
echo "exit=$?" >> rg-s3p7c1.log
timeout -k 60 7200 python3 $B/oraclesplit.py $CUR $PAR S3p7c1-o --extra $H/mutd --modes default,nonarrow,nopeep > oracle-s3p7c1.log 2>&1
echo "exit=$?" >> oracle-s3p7c1.log
cp $CUR/build/oraclesplit/S3p7c1-o.tsv $H/oracle-s3p7c1.tsv
timeout -k 60 7200 python3 $B/sansplit.py $CUR S3p7c1-s --extra $H/mutd --extra $H/neg --extra $H/enumq > san-s3p7c1.log 2>&1
echo "exit=$?" >> san-s3p7c1.log
timeout -k 60 7200 python3 $B/timesplit.py $CUR $PAR S3p7c1-t --tests --rounds 3 --modes "plain:" > time-s3p7c1.log 2>&1
echo "exit=$?" >> time-s3p7c1.log
timeout -k 60 7200 python3 $B/timesplit.py $CUR $PAR S3p7c1-tx --extra $H/mutd --rounds 2 --modes "plain:" > time-x-s3p7c1.log 2>&1
echo "exit=$?" >> time-x-s3p7c1.log
echo CHAIN-DONE >> time-x-s3p7c1.log
