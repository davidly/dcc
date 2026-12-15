# Proof FAIL: S3p7f1 (/home/dave/dcc-wt/s3p7f1 23ecf427)

head 23ecf427bf1312e0e0eeb6c1d185da01ccf0be99, parent /home/dave/dcc-wt/s3p7e-base, type fix, 2026-12-11 22:38:12

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 12.9 | 23ecf427 | clean, main is an ancestor, rebuilt ./dcc (v4.0.0-220-g23ecf427) | /home/dave/dcc-wt/s3p7f1/build/prove/S3p7f1-pre.log |
| gate | PASS | 81.7 | 23ecf427 | 23ecf427 full PASS clean 2026-12-11T22:25:55+11:00 | /home/dave/dcc-wt/s3p7f1/build/prove/S3p7f1-gate.log |
| rg | PASS | 44.7 | 23ecf427 | DIFF 289 (to classify): tests/attnc11.c gline mac; tests/attnc11.c nonarrow mac; tests/attnc11.c plain mac | /home/dave/dcc-wt/s3p7f1/build/prove/S3p7f1-rg.log |
| rg-e1 | PASS | 43.9 | 23ecf427 | DIFF 289 (to classify): tests/attnc11.c gline mac; tests/attnc11.c nonarrow mac; tests/attnc11.c plain mac | /home/dave/dcc-wt/s3p7f1/build/prove/S3p7f1-rg-e1.log |
| rg-x | PASS | 211.3 | 23ecf427 | DIFF 725 (to classify): /home/dave/dcc-plan/probe/S3p7c/mut/a000016.c gline mac; /home/dave/dcc-plan/probe/S3p7c/mut/a000016.c nonarrow mac; /home/dave/dcc-plan/probe/S3p7c/mut/a000016.c plain mac | /home/dave/dcc-wt/s3p7f1/build/prove/S3p7f1-rg-x.log |
| fuzz | FAIL | 436.9 | 23ecf427 | fuzzsplit rc=0; BLK1: 251 programs, parent 200; BLK1: ok 212 outside the parent range 160-161; BLK2: 251 programs, parent 200; BLK1:ok212,INVALID1,limit-only38 BLK2:ok224,limit-only27 FLT:ok169,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s3p7f1/build/prove/S3p7f1-fuzz.log |
| perf | SKIP | 0 | 23ecf427 | not run: fuzz failed |  |
| deadcode | SKIP | 0 | 23ecf427 | not run: fuzz failed |  |
| verify | SKIP | 0 | 23ecf427 | not run: fuzz failed |  |

`steps=5/9`
