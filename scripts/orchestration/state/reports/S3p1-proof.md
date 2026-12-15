# Proof FAIL: S3p1 (/home/dave/dcc-wt/s3p1 f66c3600)

head f66c3600f82fb303c99117943c69f4cc3249879a, parent /home/dave/dcc-wt/s3p1-base, type refactor, 2026-12-10 15:31:38

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | f66c3600 | clean, dfc5696d is an ancestor, ./dcc is v4.0.0-209-gf66c3600 | /home/dave/dcc-wt/s3p1/build/prove/S3p1-pre.log |
| gate | PASS | 631.8 | f66c3600 | f66c3600 full PASS clean 2026-12-10T15:05:23+11:00 bee | /home/dave/dcc-wt/s3p1/build/prove/S3p1-gate.log |
| rg | PASS | 71.9 | f66c3600 | RG PASS: 1005 files x 5 modes identical (bee 100%, 71s) | /home/dave/dcc-wt/s3p1/build/prove/S3p1-rg.log |
| rg-e1 | PASS | 71.1 | f66c3600 | RG PASS: 1005 files x 5 modes identical (bee 100%, 70s) | /home/dave/dcc-wt/s3p1/build/prove/S3p1-rg-e1.log |
| rg-e2 | PASS | 71.8 | f66c3600 | RG PASS: 1005 files x 5 modes identical (bee 100%, 71s) | /home/dave/dcc-wt/s3p1/build/prove/S3p1-rg-e2.log |
| rg-x | PASS | 349.2 | f66c3600 | RG PASS: 4660 files x 5 modes identical (bee 100%, 348s) | /home/dave/dcc-wt/s3p1/build/prove/S3p1-rg-x.log |
| fuzz | FAIL | 1010.7 | f66c3600 | fuzzsplit rc=0; BLK1: 217 programs, parent 200; BLK1: ok 178 outside the parent range 160-161; BLK2: 217 programs, parent 200; BLK1:ok178,limit-only39 BLK2:ok188,limit-only29 FLT:ok135,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s3p1/build/prove/S3p1-fuzz.log |
| perf | SKIP | 0 | f66c3600 | not run: fuzz failed |  |
| deadcode | SKIP | 0 | f66c3600 | not run: fuzz failed |  |
| verify | SKIP | 0 | f66c3600 | not run: fuzz failed |  |

`steps=6/10`
