# Proof FAIL: S3p4rb (/home/dave/dcc-wt/s3p4 65b68aca)

head 65b68acad927705b08b1cb9530ae8b82c34e7656, parent /home/dave/dcc-wt/s3p4-base, type fix, 2026-12-10 17:30:12

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 28.5 | 65b68aca | clean, main is an ancestor, rebuilt ./dcc (v4.0.0-212-g65b68aca) | /home/dave/dcc-wt/s3p4/build/prove/S3p4rb-pre.log |
| gate | PASS | 362.9 | 65b68aca | 65b68aca full PASS clean 2026-12-10T17:08:25+11:00 bee | /home/dave/dcc-wt/s3p4/build/prove/S3p4rb-gate.log |
| rg | PASS | 42.2 | 65b68aca | DIFF 24 (to classify): tests/tinlcap1.c gline mac; tests/tinlcap1.c nonarrow mac; tests/tinlcap1.c plain mac | /home/dave/dcc-wt/s3p4/build/prove/S3p4rb-rg.log |
| rg-e1 | PASS | 45.2 | 65b68aca | DIFF 24 (to classify): tests/tinlcap1.c gline mac; tests/tinlcap1.c nonarrow mac; tests/tinlcap1.c plain mac | /home/dave/dcc-wt/s3p4/build/prove/S3p4rb-rg-e1.log |
| rg-e2 | PASS | 44.3 | 65b68aca | DIFF 24 (to classify): tests/tinlcap1.c gline mac; tests/tinlcap1.c nonarrow mac; tests/tinlcap1.c plain mac | /home/dave/dcc-wt/s3p4/build/prove/S3p4rb-rg-e2.log |
| rg-e3 | PASS | 43.0 | 65b68aca | DIFF 24 (to classify): tests/tinlcap1.c gline mac; tests/tinlcap1.c nonarrow mac; tests/tinlcap1.c plain mac | /home/dave/dcc-wt/s3p4/build/prove/S3p4rb-rg-e3.log |
| rg-x | PASS | 534.1 | 65b68aca | DIFF 10012 (to classify): /home/dave/dcc-plan/probe/S3p4/cr/alias2.c gline mac; /home/dave/dcc-plan/probe/S3p4/cr/alias2.c nonarrow mac; /home/dave/dcc-plan/probe/S3p4/cr/alias2.c plain mac | /home/dave/dcc-wt/s3p4/build/prove/S3p4rb-rg-x.log |
| fuzz | FAIL | 397.7 | 65b68aca | fuzzsplit rc=0; BLK1: 251 programs, parent 200; BLK1: ok 212 outside the parent range 160-161; BLK2: 251 programs, parent 200; BLK1:ok212,limit-only39 BLK2:ok222,limit-only29 FLT:ok169,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s3p4/build/prove/S3p4rb-fuzz.log |
| perf | PASS | 0.0 | 65b68aca | 0 changed, 6 appended: "tinlcap1" "tinlcap2" "tinlcap3" "tinlcap4" "tinlcap5" "tinlcap6" | /home/dave/dcc-wt/s3p4/build/prove/S3p4rb-perf.log |
| deadcode | PASS | 133.1 | 65b68aca | 103 entries (limit 103), list /home/dave/dcc-wt/s3p4/build/prove/S3p4rb-deadcode.txt | /home/dave/dcc-wt/s3p4/build/prove/S3p4rb-deadcode.log |
| verify | PASS | 67.5 | 65b68aca | VERIFY OK | /home/dave/dcc-wt/s3p4/build/prove/S3p4rb-verify.log |

`steps=10/11`
