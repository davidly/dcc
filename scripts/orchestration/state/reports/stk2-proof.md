# Proof PASS: stk2 (/home/dave/dcc-wt/stk fabaa1e8)

head fabaa1e8de8d981eb2f832f95865b1fd2d833e94, parent /home/dave/dcc-wt/par, type fix, 2027-01-02 18:41:35

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | fabaa1e8 | clean, main is an ancestor, ./dcc is v4.0.0-549-gfabaa1e8 | /home/dave/dcc-wt/stk/build/prove/stk2-pre.log |
| gate | PASS | 89.8 | fabaa1e8 | fabaa1e8 full PASS clean 2027-01-02T18:31:59+11:00 | /home/dave/dcc-wt/stk/build/prove/stk2-gate.log |
| rg | PASS | 51.0 | fabaa1e8 | DIFF 90 (to classify): tests/diagnostics/ast-function-deref.c g err; tests/diagnostics/ast-function-deref.c gline err; tests/diagnostics/ast-function-deref.c nonarrow err | /home/dave/dcc-wt/stk/build/prove/stk2-rg.log |
| rg-e1 | PASS | 52.0 | fabaa1e8 | DIFF 90 (to classify): tests/diagnostics/ast-function-deref.c g err; tests/diagnostics/ast-function-deref.c gline err; tests/diagnostics/ast-function-deref.c nonarrow err | /home/dave/dcc-wt/stk/build/prove/stk2-rg-e1.log |
| rg-x | PASS | 38.2 | fabaa1e8 | RG PASS: 362 files x 5 modes identical (local 31% mint 32% bee 36%, 37s) | /home/dave/dcc-wt/stk/build/prove/stk2-rg-x.log |
| fuzz | PASS | 325.0 | fabaa1e8 | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/stk/build/prove/stk2-fuzz.log |
| perf | PASS | 0.0 | fabaa1e8 | 0 row(s) lowered, 7 appended: tbug390 tsizety tbug445 tfnderef tfntypd tfnargs tfnrev | /home/dave/dcc-wt/stk/build/prove/stk2-perf.log |
| deadcode | PASS | 57.7 | fabaa1e8 | 2 entries (limit 2), list /home/dave/dcc-wt/stk/build/prove/stk2-deadcode.txt | /home/dave/dcc-wt/stk/build/prove/stk2-deadcode.log |
| verify | PASS | 51.6 | fabaa1e8 | VERIFY OK | /home/dave/dcc-wt/stk/build/prove/stk2-verify.log |

`steps=9/9`
