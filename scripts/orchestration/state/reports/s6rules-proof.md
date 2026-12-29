# Proof PASS: s6rules (/home/dave/dcc-wt/rules 15d55541)

head 15d555413f573dbe21daf741ec96218352f510d7, parent /home/dave/dcc-wt/rules-parent, type fix, 2026-12-30 02:30:09

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 15d55541 | clean, main is an ancestor, ./dcc is v4.0.0-430-g15d55541 | /home/dave/dcc-wt/rules/build/prove/s6rules-pre.log |
| gate | PASS | 102.9 | 15d55541 | 15d55541 full PASS clean 2026-12-30T02:20:20+11:00 dgbee | /home/dave/dcc-wt/rules/build/prove/s6rules-gate.log |
| rg | PASS | 58.5 | 15d55541 | DIFF 20 (to classify): tests/diagnostics/row-pointer-wide-step.c g err; tests/diagnostics/row-pointer-wide-step.c g mac; tests/diagnostics/row-pointer-wide-step.c g rc | /home/dave/dcc-wt/rules/build/prove/s6rules-rg.log |
| rg-e1 | PASS | 58.7 | 15d55541 | DIFF 20 (to classify): tests/diagnostics/row-pointer-wide-step.c g err; tests/diagnostics/row-pointer-wide-step.c g mac; tests/diagnostics/row-pointer-wide-step.c g rc | /home/dave/dcc-wt/rules/build/prove/s6rules-rg-e1.log |
| rg-x | PASS | 36.2 | 15d55541 | RG PASS: 362 files x 5 modes identical (local 51% bee 49%, 36s) | /home/dave/dcc-wt/rules/build/prove/s6rules-rg-x.log |
| fuzz | PASS | 324.9 | 15d55541 | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/rules/build/prove/s6rules-fuzz.log |
| perf | PASS | 0.0 | 15d55541 | 0 row(s) lowered, 1 appended: trowparm | /home/dave/dcc-wt/rules/build/prove/s6rules-perf.log |
| deadcode | PASS | 57.2 | 15d55541 | 2 entries (limit 2), list /home/dave/dcc-wt/rules/build/prove/s6rules-deadcode.txt | /home/dave/dcc-wt/rules/build/prove/s6rules-deadcode.log |
| verify | PASS | 52.8 | 15d55541 | VERIFY OK | /home/dave/dcc-wt/rules/build/prove/s6rules-verify.log |

`steps=9/9`
