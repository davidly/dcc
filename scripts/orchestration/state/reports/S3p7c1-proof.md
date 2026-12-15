# Proof FAIL: S3p7c1 (/home/dave/dcc-wt/s3p7c1 71883196)

head 71883196e7ceb3a59a22e5d5aee03b40fd898ae8, parent /home/dave/dcc-wt/s3p7c1-base, type fix, 2026-12-11 14:57:34

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 47.0 | 71883196 | clean, main is an ancestor, rebuilt ./dcc (v4.0.0-218-g71883196) | /home/dave/dcc-wt/s3p7c1/build/prove/S3p7c1-pre.log |
| gate | PASS | 847.1 | 71883196 | 71883196 full PASS clean 2026-12-11T14:39:40+11:00 | /home/dave/dcc-wt/s3p7c1/build/prove/S3p7c1-gate.log |
| rg | PASS | 41.7 | 71883196 | DIFF 26 (to classify): tests/tfconv.c g mac; tests/tfconv.c gline mac; tests/tfconv.c nonarrow mac | /home/dave/dcc-wt/s3p7c1/build/prove/S3p7c1-rg.log |
| rg-x | PASS | 486.8 | 71883196 | DIFF 10515 (to classify): /home/dave/dcc-plan/probe/S3p7c/mut/a000001.c gline mac; /home/dave/dcc-plan/probe/S3p7c/mut/a000003.c g mac; /home/dave/dcc-plan/probe/S3p7c/mut/a000003.c gline mac | /home/dave/dcc-wt/s3p7c1/build/prove/S3p7c1-rg-x.log |
| fuzz | FAIL | 545.4 | 71883196 | fuzzsplit rc=0; BLK1: 234 programs, parent 200; BLK1: limit-only 38 outside the parent range 39-39; BLK1: ok 195 outside the parent range 160-161; BLK1:ok195,INVALID1,limit-only38 BLK2:ok206,limit-only28 FLT:ok152,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s3p7c1/build/prove/S3p7c1-fuzz.log |
| perf | SKIP | 0 | 71883196 | not run: fuzz failed |  |
| deadcode | SKIP | 0 | 71883196 | not run: fuzz failed |  |
| verify | SKIP | 0 | 71883196 | not run: fuzz failed |  |

`steps=4/8`
