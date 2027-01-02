# Proof PASS: A100 (/home/dave/dcc-wt/ast f7b14373)

head f7b1437319c0cf1590d1aa9456dbca9cebe1e4b9, parent /home/dave/dcc-wt/astp, type fix, 2027-01-02 22:08:45

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | f7b14373 | clean, main is an ancestor, ./dcc is v4.0.0-557-gf7b14373 | /home/dave/dcc-wt/ast/build/prove/A100-pre.log |
| gate | PASS | 75.6 | f7b14373 | f7b14373 full PASS clean 2027-01-02T21:57:29+11:00 | /home/dave/dcc-wt/ast/build/prove/A100-gate.log |
| rg | PASS | 57.5 | f7b14373 | DIFF 27 (to classify): tests/tanonsz.c g mac; tests/tanonsz.c gline mac; tests/tearlyb.c g mac | /home/dave/dcc-wt/ast/build/prove/A100-rg.log |
| rg-e1 | PASS | 54.9 | f7b14373 | DIFF 27 (to classify): tests/tanonsz.c g mac; tests/tanonsz.c gline mac; tests/tearlyb.c g mac | /home/dave/dcc-wt/ast/build/prove/A100-rg-e1.log |
| rg-x | PASS | 37.6 | f7b14373 | RG PASS: 362 files x 5 modes identical (local 38% mint 24% bee 38%, 37s) | /home/dave/dcc-wt/ast/build/prove/A100-rg-x.log |
| fuzz | PASS | 425.6 | f7b14373 | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/ast/build/prove/A100-fuzz.log |
| perf | PASS | 0.0 | f7b14373 | 2 row(s) lowered: tstrcall tnestfp, 1 appended: tearlyb | /home/dave/dcc-wt/ast/build/prove/A100-perf.log |
| deadcode | PASS | 50.2 | f7b14373 | 2 entries (limit 2), list /home/dave/dcc-wt/ast/build/prove/A100-deadcode.txt | /home/dave/dcc-wt/ast/build/prove/A100-deadcode.log |
| verify | PASS | 50.3 | f7b14373 | VERIFY OK | /home/dave/dcc-wt/ast/build/prove/A100-verify.log |

`steps=9/9`
