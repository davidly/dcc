# Proof FAIL: S3p1b (/home/dave/dcc-wt/s3p1b ff575017)

head ff57501769808e0dde6b697c33aae860a25e9d0d, parent /home/dave/dcc-wt/s3p1b-base, type refactor, 2026-12-10 22:48:44

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 45.0 | ff575017 | clean, main is an ancestor, rebuilt ./dcc (v4.0.0-213-gff575017) | /home/dave/dcc-wt/s3p1b/build/prove/S3p1b-pre.log |
| gate | PASS | 99.4 | ff575017 | ff575017 full PASS clean 2026-12-10T22:36:13+11:00 mint | /home/dave/dcc-wt/s3p1b/build/prove/S3p1b-gate.log |
| rg | PASS | 81.3 | ff575017 | RG PASS: 1011 files x 5 modes identical (mint 100%, 81s) | /home/dave/dcc-wt/s3p1b/build/prove/S3p1b-rg.log |
| rg-e1 | PASS | 81.4 | ff575017 | RG PASS: 1011 files x 5 modes identical (mint 100%, 81s) | /home/dave/dcc-wt/s3p1b/build/prove/S3p1b-rg-e1.log |
| fuzz | FAIL | 587.4 | ff575017 | fuzzsplit rc=0; BLK1: 234 programs, parent 200; BLK1: ok 195 outside the parent range 160-161; BLK2: 234 programs, parent 200; BLK1:ok195,limit-only39 BLK2:ok205,limit-only29 FLT:ok152,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s3p1b/build/prove/S3p1b-fuzz.log |
| perf | SKIP | 0 | ff575017 | not run: fuzz failed |  |
| deadcode | SKIP | 0 | ff575017 | not run: fuzz failed |  |
| verify | SKIP | 0 | ff575017 | not run: fuzz failed |  |

`steps=4/8`
