# Proof PASS: stk3 (/home/dave/dcc-wt/stk 827a81b7)

head 827a81b7410f4bdb715ffc672193c80c4a00af6b, parent /home/dave/dcc-wt/par, type fix, 2027-01-02 19:04:58

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 827a81b7 | clean, main is an ancestor, ./dcc is v4.0.0-549-g827a81b7 | /home/dave/dcc-wt/stk/build/prove/stk3-pre.log |
| gate | PASS | 94.3 | 827a81b7 | 827a81b7 full PASS clean 2027-01-02T18:55:21+11:00 | /home/dave/dcc-wt/stk/build/prove/stk3-gate.log |
| rg | PASS | 52.2 | 827a81b7 | DIFF 90 (to classify): tests/diagnostics/ast-function-deref.c g err; tests/diagnostics/ast-function-deref.c gline err; tests/diagnostics/ast-function-deref.c nonarrow err | /home/dave/dcc-wt/stk/build/prove/stk3-rg.log |
| rg-e1 | PASS | 51.4 | 827a81b7 | DIFF 90 (to classify): tests/diagnostics/ast-function-deref.c g err; tests/diagnostics/ast-function-deref.c gline err; tests/diagnostics/ast-function-deref.c nonarrow err | /home/dave/dcc-wt/stk/build/prove/stk3-rg-e1.log |
| rg-x | PASS | 37.3 | 827a81b7 | RG PASS: 362 files x 5 modes identical (local 30% mint 31% bee 38%, 36s) | /home/dave/dcc-wt/stk/build/prove/stk3-rg-x.log |
| fuzz | PASS | 318.8 | 827a81b7 | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/stk/build/prove/stk3-fuzz.log |
| perf | PASS | 0.0 | 827a81b7 | 0 row(s) lowered, 7 appended: tbug390 tsizety tbug445 tfnderef tfntypd tfnargs tfnrev | /home/dave/dcc-wt/stk/build/prove/stk3-perf.log |
| deadcode | PASS | 58.5 | 827a81b7 | 2 entries (limit 2), list /home/dave/dcc-wt/stk/build/prove/stk3-deadcode.txt | /home/dave/dcc-wt/stk/build/prove/stk3-deadcode.log |
| verify | PASS | 58.7 | 827a81b7 | VERIFY OK | /home/dave/dcc-wt/stk/build/prove/stk3-verify.log |

`steps=9/9`
