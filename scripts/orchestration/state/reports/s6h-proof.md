# Proof PASS: s6h (/home/dave/dcc-wt/s6 2e58fbb2)

head 2e58fbb2236c268744ccbd7c41ee5f62e5cab4a7, parent /home/dave/dcc-wt/s6-parent, type fix, 2026-12-30 04:08:00

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 2e58fbb2 | clean, main is an ancestor, ./dcc is v4.0.0-436-g2e58fbb2 | /home/dave/dcc-wt/s6/build/prove/s6h-pre.log |
| gate | PASS | 98.5 | 2e58fbb2 | 2e58fbb2 full PASS clean 2026-12-30T03:57:59+11:00 | /home/dave/dcc-wt/s6/build/prove/s6h-gate.log |
| rg | PASS | 51.2 | 2e58fbb2 | DIFF 32 (to classify): tests/diagnostics/struct-member-no-progress.c g mac; tests/diagnostics/struct-member-no-progress.c gline mac; tests/tanonsz.c g mac | /home/dave/dcc-wt/s6/build/prove/s6h-rg.log |
| rg-e1 | PASS | 49.7 | 2e58fbb2 | DIFF 32 (to classify): tests/diagnostics/struct-member-no-progress.c g mac; tests/diagnostics/struct-member-no-progress.c gline mac; tests/tanonsz.c g mac | /home/dave/dcc-wt/s6/build/prove/s6h-rg-e1.log |
| rg-x | PASS | 36.8 | 2e58fbb2 | DIFF 26 (to classify): /home/dave/dcc-plan/repro-s6/probes/b3.c g mac; /home/dave/dcc-plan/repro-s6/probes/b3.c gline mac; /home/dave/dcc-plan/repro-s6/probes/b8.c g mac | /home/dave/dcc-wt/s6/build/prove/s6h-rg-x.log |
| fuzz | PASS | 322.4 | 2e58fbb2 | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s6/build/prove/s6h-fuzz.log |
| perf | PASS | 0.0 | 2e58fbb2 | 1 row(s) lowered: tbrstr, 0 appended | /home/dave/dcc-wt/s6/build/prove/s6h-perf.log |
| deadcode | PASS | 59.4 | 2e58fbb2 | 2 entries (limit 2), list /home/dave/dcc-wt/s6/build/prove/s6h-deadcode.txt | /home/dave/dcc-wt/s6/build/prove/s6h-deadcode.log |
| verify | PASS | 81.7 | 2e58fbb2 | VERIFY OK | /home/dave/dcc-wt/s6/build/prove/s6h-verify.log |

`steps=9/9`
