# Proof PASS: types2 (/home/dave/dcc-wt/ty c1b69119)

head c1b69119a3e9a3039ee3257611bf30f44e17fb87, parent /home/dave/dcc-wt/typ, type fix, 2026-12-30 12:13:27

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | c1b69119 | clean, b9514fcdc219075704c1d58a5736fb6226a6b7c2 is an ancestor, ./dcc is v4.0.0-464-gc1b69119 | /home/dave/dcc-wt/ty/build/prove/types2-pre.log |
| gate | PASS | 83.8 | c1b69119 | c1b69119 full PASS clean 2026-12-30T12:03:53+11:00 | /home/dave/dcc-wt/ty/build/prove/types2-gate.log |
| rg | PASS | 50.6 | c1b69119 | DIFF 140 (to classify): tests/a1.c gline mac; tests/adaint.c gline mac; tests/cint.c gline mac | /home/dave/dcc-wt/ty/build/prove/types2-rg.log |
| rg-e1 | PASS | 45.9 | c1b69119 | DIFF 140 (to classify): tests/a1.c gline mac; tests/adaint.c gline mac; tests/cint.c gline mac | /home/dave/dcc-wt/ty/build/prove/types2-rg-e1.log |
| rg-x | PASS | 37.0 | c1b69119 | DIFF 49 (to classify): /home/dave/dcc-plan/repro-s6/probes/bug299.c gline mac; /home/dave/dcc-plan/repro-s6/probes/bug299.c nonarrow mac; /home/dave/dcc-plan/repro-s6/probes/bug299.c plain mac | /home/dave/dcc-wt/ty/build/prove/types2-rg-x.log |
| fuzz | PASS | 332.9 | c1b69119 | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/ty/build/prove/types2-fuzz.log |
| perf | PASS | 0.0 | c1b69119 | 1 row(s) lowered: ttdstr, 10 appended: tfpdecl tgdeclst trowdecl tszrow tptrrow tptrstep trowcast trowinit trowinl trowmem | /home/dave/dcc-wt/ty/build/prove/types2-perf.log |
| deadcode | PASS | 53.9 | c1b69119 | 2 entries (limit 2), list /home/dave/dcc-wt/ty/build/prove/types2-deadcode.txt | /home/dave/dcc-wt/ty/build/prove/types2-deadcode.log |
| verify | PASS | 53.9 | c1b69119 | VERIFY OK | /home/dave/dcc-wt/ty/build/prove/types2-verify.log |

`steps=9/9`
