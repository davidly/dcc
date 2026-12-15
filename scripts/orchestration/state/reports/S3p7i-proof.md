# Proof FAIL: S3p7i (/home/dave/dcc-wt/s3p7i c3489e10)

head c3489e105c2ff415131ae88a9abe50ccb2fceb8b, parent /home/dave/dcc-wt/s3p7g-base, type refactor, 2026-12-12 12:47:46

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 19.7 | c3489e10 | clean, main is an ancestor, rebuilt ./dcc (v4.0.0-225-gc3489e10) | /home/dave/dcc-wt/s3p7i/build/prove/S3p7i-pre.log |
| gate | PASS | 732.3 | c3489e10 | c3489e10 full PASS clean 2026-12-12T12:03:13+11:00 mint | /home/dave/dcc-wt/s3p7i/build/prove/S3p7i-gate.log |
| rg | PASS | 84.8 | c3489e10 | RG PASS: 1022 files x 5 modes identical (mint 100%, 84s) | /home/dave/dcc-wt/s3p7i/build/prove/S3p7i-rg.log |
| rg-e1 | PASS | 85.4 | c3489e10 | RG PASS: 1022 files x 5 modes identical (mint 100%, 85s) | /home/dave/dcc-wt/s3p7i/build/prove/S3p7i-rg-e1.log |
| rg-x | FAIL | 2502.9 | c3489e10 | 7 DIFF, 0 LEAK: RG FAIL: 7 difference(s) in 12676 files x 5 modes (mint 100%, 2502s; logs /home/dave/dcc-wt/s3p7i/build/rgsplit) | /home/dave/dcc-wt/s3p7i/build/prove/S3p7i-rg-x.log |
| fuzz | SKIP | 0 | c3489e10 | not run: rg-x failed |  |
| perf | SKIP | 0 | c3489e10 | not run: rg-x failed |  |
| deadcode | SKIP | 0 | c3489e10 | not run: rg-x failed |  |
| verify | SKIP | 0 | c3489e10 | not run: rg-x failed |  |

`steps=4/9`
