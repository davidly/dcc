# Proof PASS: stk (/home/dave/dcc-wt/stk ec179e8b)

head ec179e8b714dde684a3761279b14c8f8ed5a42ed, parent /home/dave/dcc-wt/par, type fix, 2027-01-02 18:16:17

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | ec179e8b | clean, main is an ancestor, ./dcc is v4.0.0-549-gec179e8b | /home/dave/dcc-wt/stk/build/prove/stk-pre.log |
| gate | PASS | 131.6 | ec179e8b | ec179e8b full PASS clean 2027-01-02T18:05:17+11:00 | /home/dave/dcc-wt/stk/build/prove/stk-gate.log |
| rg | PASS | 49.7 | ec179e8b | DIFF 90 (to classify): tests/diagnostics/ast-function-deref.c g err; tests/diagnostics/ast-function-deref.c gline err; tests/diagnostics/ast-function-deref.c nonarrow err | /home/dave/dcc-wt/stk/build/prove/stk-rg.log |
| rg-e1 | PASS | 50.1 | ec179e8b | DIFF 90 (to classify): tests/diagnostics/ast-function-deref.c g err; tests/diagnostics/ast-function-deref.c gline err; tests/diagnostics/ast-function-deref.c nonarrow err | /home/dave/dcc-wt/stk/build/prove/stk-rg-e1.log |
| rg-x | PASS | 37.9 | ec179e8b | RG PASS: 362 files x 5 modes identical (local 30% mint 33% bee 37%, 37s) | /home/dave/dcc-wt/stk/build/prove/stk-rg-x.log |
| fuzz | PASS | 395.5 | ec179e8b | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/stk/build/prove/stk-fuzz.log |
| perf | PASS | 0.0 | ec179e8b | 0 row(s) lowered, 7 appended: tbug390 tsizety tbug445 tfnderef tfntypd tfnargs tfnrev | /home/dave/dcc-wt/stk/build/prove/stk-perf.log |
| deadcode | PASS | 64.0 | ec179e8b | 2 entries (limit 2), list /home/dave/dcc-wt/stk/build/prove/stk-deadcode.txt | /home/dave/dcc-wt/stk/build/prove/stk-deadcode.log |
| verify | PASS | 63.2 | ec179e8b | VERIFY OK | /home/dave/dcc-wt/stk/build/prove/stk-verify.log |

`steps=9/9`
