# Proof PASS: types2b (/home/dave/dcc-wt/tyf bb0abaf6)

head bb0abaf61ff8c20af9d06bdb5bf6c0a9ee9b8cd3, parent /home/dave/dcc-wt/tyo, type fix, 2026-12-30 20:54:48

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 13.4 | bb0abaf6 | clean, 2bb515a036757c8b915683c22f85618b176d66a3 is an ancestor, rebuilt ./dcc (v4.0.0-483-gbb0abaf6) | /home/dave/dcc-wt/tyf/build/prove/types2b-pre.log |
| gate | PASS | 79.2 | bb0abaf6 | bb0abaf6 full PASS clean 2026-12-30T20:45:30+11:00 | /home/dave/dcc-wt/tyf/build/prove/types2b-gate.log |
| rg | PASS | 49.7 | bb0abaf6 | DIFF 318 (to classify): tests/tarrcast.c g mac; tests/tarrcast.c gline mac; tests/tarrcast.c nonarrow mac | /home/dave/dcc-wt/tyf/build/prove/types2b-rg.log |
| rg-e1 | PASS | 49.9 | bb0abaf6 | DIFF 318 (to classify): tests/tarrcast.c g mac; tests/tarrcast.c gline mac; tests/tarrcast.c nonarrow mac | /home/dave/dcc-wt/tyf/build/prove/types2b-rg-e1.log |
| rg-x | PASS | 36.3 | bb0abaf6 | DIFF 139 (to classify): /home/dave/dcc-plan/repro-s6/probes/bug299.c gline mac; /home/dave/dcc-plan/repro-s6/probes/bug299.c nonarrow mac; /home/dave/dcc-plan/repro-s6/probes/bug299.c plain mac | /home/dave/dcc-wt/tyf/build/prove/types2b-rg-x.log |
| fuzz | PASS | 312.4 | bb0abaf6 | BLK1:ok181,INVALID1,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/tyf/build/prove/types2b-fuzz.log |
| perf | PASS | 0.0 | bb0abaf6 | 1 row(s) lowered: ttdstr, 22 appended: trowdecl tszrow tptrrow trowcast trowinit trowinl trowmem trowdeep trowslot tmemptr tptrdeep tarrcast tcondarg tcastrow tptrlev tptrsub tvoidpp tptrinc tptrtst tfpdeep tfparr tptrasg | /home/dave/dcc-wt/tyf/build/prove/types2b-perf.log |
| deadcode | PASS | 52.8 | bb0abaf6 | 2 entries (limit 2), list /home/dave/dcc-wt/tyf/build/prove/types2b-deadcode.txt | /home/dave/dcc-wt/tyf/build/prove/types2b-deadcode.log |
| verify | PASS | 57.3 | bb0abaf6 | VERIFY OK | /home/dave/dcc-wt/tyf/build/prove/types2b-verify.log |

`steps=9/9`
