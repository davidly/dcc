# Proof PASS: stk5 (/home/dave/dcc-wt/stk 74daa965)

head 74daa965998c8fb126c2bb88bcb339e124d6f5aa, parent /home/dave/dcc-wt/par, type fix, 2027-01-02 19:36:21

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 74daa965 | clean, main is an ancestor, ./dcc is v4.0.0-549-g74daa965 | /home/dave/dcc-wt/stk/build/prove/stk5-pre.log |
| gate | PASS | 89.0 | 74daa965 | 74daa965 full PASS clean 2027-01-02T19:26:59+11:00 | /home/dave/dcc-wt/stk/build/prove/stk5-gate.log |
| rg | PASS | 52.5 | 74daa965 | DIFF 90 (to classify): tests/diagnostics/ast-function-deref.c g err; tests/diagnostics/ast-function-deref.c gline err; tests/diagnostics/ast-function-deref.c nonarrow err | /home/dave/dcc-wt/stk/build/prove/stk5-rg.log |
| rg-e1 | PASS | 52.8 | 74daa965 | DIFF 90 (to classify): tests/diagnostics/ast-function-deref.c g err; tests/diagnostics/ast-function-deref.c gline err; tests/diagnostics/ast-function-deref.c nonarrow err | /home/dave/dcc-wt/stk/build/prove/stk5-rg-e1.log |
| rg-x | PASS | 36.9 | 74daa965 | RG PASS: 362 files x 5 modes identical (local 31% mint 32% bee 37%, 36s) | /home/dave/dcc-wt/stk/build/prove/stk5-rg-x.log |
| fuzz | PASS | 319.8 | 74daa965 | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/stk/build/prove/stk5-fuzz.log |
| perf | PASS | 0.0 | 74daa965 | 0 row(s) lowered, 7 appended: tbug390 tsizety tbug445 tfnderef tfntypd tfnargs tfnrev | /home/dave/dcc-wt/stk/build/prove/stk5-perf.log |
| deadcode | PASS | 49.9 | 74daa965 | 2 entries (limit 2), list /home/dave/dcc-wt/stk/build/prove/stk5-deadcode.txt | /home/dave/dcc-wt/stk/build/prove/stk5-deadcode.log |
| verify | PASS | 50.8 | 74daa965 | VERIFY OK | /home/dave/dcc-wt/stk/build/prove/stk5-verify.log |

`steps=9/9`
