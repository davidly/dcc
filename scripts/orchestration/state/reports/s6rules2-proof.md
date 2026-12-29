# Proof PASS: s6rules2 (/home/dave/dcc-wt/rules2 2fbfc156)

head 2fbfc156e6404d071b4995103a1a65a2cb685875, parent /home/dave/dcc-wt/rules-parent, type fix, 2026-12-30 02:42:05

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 2fbfc156 | clean, main is an ancestor, ./dcc is v4.0.0-430-g2fbfc156 | /home/dave/dcc-wt/rules2/build/prove/s6rules2-pre.log |
| gate | PASS | 104.0 | 2fbfc156 | 2fbfc156 full PASS clean 2026-12-30T02:32:13+11:00 dgbee | /home/dave/dcc-wt/rules2/build/prove/s6rules2-gate.log |
| rg | PASS | 55.9 | 2fbfc156 | DIFF 15 (to classify): tests/diagnostics/row-pointer-wide-step.c g err; tests/diagnostics/row-pointer-wide-step.c g mac; tests/diagnostics/row-pointer-wide-step.c g rc | /home/dave/dcc-wt/rules2/build/prove/s6rules2-rg.log |
| rg-e1 | PASS | 57.1 | 2fbfc156 | DIFF 15 (to classify): tests/diagnostics/row-pointer-wide-step.c g err; tests/diagnostics/row-pointer-wide-step.c g mac; tests/diagnostics/row-pointer-wide-step.c g rc | /home/dave/dcc-wt/rules2/build/prove/s6rules2-rg-e1.log |
| rg-x | PASS | 36.9 | 2fbfc156 | RG PASS: 362 files x 5 modes identical (local 53% bee 47%, 36s) | /home/dave/dcc-wt/rules2/build/prove/s6rules2-rg-x.log |
| fuzz | PASS | 328.2 | 2fbfc156 | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/rules2/build/prove/s6rules2-fuzz.log |
| perf | PASS | 0.0 | 2fbfc156 | 0 row(s) lowered, 0 appended | /home/dave/dcc-wt/rules2/build/prove/s6rules2-perf.log |
| deadcode | PASS | 56.2 | 2fbfc156 | 2 entries (limit 2), list /home/dave/dcc-wt/rules2/build/prove/s6rules2-deadcode.txt | /home/dave/dcc-wt/rules2/build/prove/s6rules2-deadcode.log |
| verify | PASS | 56.8 | 2fbfc156 | VERIFY OK | /home/dave/dcc-wt/rules2/build/prove/s6rules2-verify.log |

`steps=9/9`
