# Proof PASS: S3p6a (/home/dave/dcc-wt/s3p6a1 db793cde)

head db793cdec8f0d431a5a6cfff758e32afd9888801, parent /home/dave/dcc-wt/s3p6a1-base, type refactor, 2026-12-10 19:19:57

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | db793cde | clean, main is an ancestor, ./dcc is v4.0.0-214-gdb793cde | /home/dave/dcc-wt/s3p6a1/build/prove/S3p6a-pre.log |
| gate | PASS | 68.5 | db793cde | db793cde full PASS clean 2026-12-10T18:55:20+11:00 | /home/dave/dcc-wt/s3p6a1/build/prove/S3p6a-gate.log |
| rg | PASS | 43.1 | db793cde | RG PASS: 1011 files x 5 modes identical (local 36% mint 29% bee 34%, 42s) | /home/dave/dcc-wt/s3p6a1/build/prove/S3p6a-rg.log |
| rg-e1 | PASS | 43.5 | db793cde | RG PASS: 1011 files x 5 modes identical (local 34% mint 30% bee 36%, 43s) | /home/dave/dcc-wt/s3p6a1/build/prove/S3p6a-rg-e1.log |
| rg-x | PASS | 262.3 | db793cde | RG PASS: 8 files x 5 modes identical (local 38% mint 25% bee 38%, 30s) | /home/dave/dcc-wt/s3p6a1/build/prove/S3p6a-rg-x.log |
| perf | PASS | 0.0 | db793cde | 0 changed, 0 appended | /home/dave/dcc-wt/s3p6a1/build/prove/S3p6a-perf.log |
| deadcode | PASS | 49.6 | db793cde | 103 entries (limit 103), list /home/dave/dcc-wt/s3p6a1/build/prove/S3p6a-deadcode.txt | /home/dave/dcc-wt/s3p6a1/build/prove/S3p6a-deadcode.log |
| verify | PASS | 49.5 | db793cde | VERIFY OK | /home/dave/dcc-wt/s3p6a1/build/prove/S3p6a-verify.log |

`steps=8/8`
