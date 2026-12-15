# Proof FAIL: S3p7g1 (/home/dave/dcc-wt/s3p7g1 47f4e0c0)

head 47f4e0c0d2ce978bfcf9c1f35d5218825a5601d2, parent /home/dave/dcc-wt/s3p7g-base, type fix, 2026-12-12 11:49:36

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 13.4 | 47f4e0c0 | clean, main is an ancestor, rebuilt ./dcc (v4.0.0-225-g47f4e0c0) | /home/dave/dcc-wt/s3p7g1/build/prove/S3p7g1-pre.log |
| gate | PASS | 85.6 | 47f4e0c0 | 47f4e0c0 full PASS clean 2026-12-12T11:37:20+11:00 | /home/dave/dcc-wt/s3p7g1/build/prove/S3p7g1-gate.log |
| rg | PASS | 46.2 | 47f4e0c0 | DIFF 10 (to classify): tests/tbytpass.c stk mac; tests/tcastasg.c gline mac; tests/tcastasg.c nonarrow mac | /home/dave/dcc-wt/s3p7g1/build/prove/S3p7g1-rg.log |
| rg-e1 | PASS | 46.7 | 47f4e0c0 | DIFF 10 (to classify): tests/tbytpass.c stk mac; tests/tcastasg.c gline mac; tests/tcastasg.c nonarrow mac | /home/dave/dcc-wt/s3p7g1/build/prove/S3p7g1-rg-e1.log |
| rg-x | PASS | 213.4 | 47f4e0c0 | DIFF 4 (to classify): /home/dave/dcc-plan/probe/S3p7c/mut/a002118.c gline mac; /home/dave/dcc-plan/probe/S3p7c/mut/a002118.c nonarrow mac; /home/dave/dcc-plan/probe/S3p7c/mut/a002118.c plain mac | /home/dave/dcc-wt/s3p7g1/build/prove/S3p7g1-rg-x.log |
| fuzz | FAIL | 430.2 | 47f4e0c0 | fuzzsplit rc=0; BLK1: 251 programs, parent 200; BLK1: ok 212 outside the parent range 160-161; BLK2: 251 programs, parent 200; BLK1:ok212,INVALID1,limit-only38 BLK2:ok224,limit-only27 FLT:ok169,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s3p7g1/build/prove/S3p7g1-fuzz.log |
| perf | SKIP | 0 | 47f4e0c0 | not run: fuzz failed |  |
| deadcode | SKIP | 0 | 47f4e0c0 | not run: fuzz failed |  |
| verify | SKIP | 0 | 47f4e0c0 | not run: fuzz failed |  |

`steps=5/9`
