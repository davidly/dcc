# Proof PASS: types2b (/home/dave/dcc-wt/tyr 84b80ea8)

head 84b80ea81fc993a8be9e191df0035a82b5c9a9b9, parent /home/dave/dcc-wt/typ, type fix, 2026-12-30 14:16:10

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 84b80ea8 | clean, 4a3fb49f203337e096bb631d919514f6ab79b799 is an ancestor, ./dcc is v4.0.0-467-g84b80ea8 | /home/dave/dcc-wt/tyr/build/prove/types2b-pre.log |
| gate | PASS | 88.4 | 84b80ea8 | 84b80ea8 full PASS clean 2026-12-30T14:07:31+11:00 | /home/dave/dcc-wt/tyr/build/prove/types2b-gate.log |
| rg | PASS | 48.8 | 84b80ea8 | DIFF 142 (to classify): tests/tdeclist.c g mac; tests/tdeclist.c gline mac; tests/tdeclist.c nonarrow mac | /home/dave/dcc-wt/tyr/build/prove/types2b-rg.log |
| rg-e1 | PASS | 49.2 | 84b80ea8 | DIFF 142 (to classify): tests/tdeclist.c g mac; tests/tdeclist.c gline mac; tests/tdeclist.c nonarrow mac | /home/dave/dcc-wt/tyr/build/prove/types2b-rg-e1.log |
| rg-x | PASS | 11.5 | 84b80ea8 | DIFF 49 (to classify): /home/dave/dcc-plan/repro-s6/probes/bug299.c gline mac; /home/dave/dcc-plan/repro-s6/probes/bug299.c nonarrow mac; /home/dave/dcc-plan/repro-s6/probes/bug299.c plain mac | /home/dave/dcc-wt/tyr/build/prove/types2b-rg-x.log |
| fuzz | PASS | 305.7 | 84b80ea8 | BLK1:ok181,INVALID1,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/tyr/build/prove/types2b-fuzz.log |
| perf | PASS | 0.0 | 84b80ea8 | 1 row(s) lowered: ttdstr, 9 appended: trowdecl tszrow tptrrow trowcast trowinit trowinl trowmem trowdeep trowslot | /home/dave/dcc-wt/tyr/build/prove/types2b-perf.log |
| deadcode | PASS | 51.8 | 84b80ea8 | 2 entries (limit 2), list /home/dave/dcc-wt/tyr/build/prove/types2b-deadcode.txt | /home/dave/dcc-wt/tyr/build/prove/types2b-deadcode.log |
| verify | PASS | 51.7 | 84b80ea8 | VERIFY OK | /home/dave/dcc-wt/tyr/build/prove/types2b-verify.log |

`steps=9/9`
