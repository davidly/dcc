# Proof PASS: s6l (/home/dave/dcc-wt/s6b 5ab2f434)

head 5ab2f434f4a77a3e523e23c14bd41e78ddc4a8d4, parent /home/dave/dcc-wt/s6, type fix, 2026-12-30 07:12:47

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 5ab2f434 | clean, main is an ancestor, ./dcc is v4.0.0-449-g5ab2f434 | /home/dave/dcc-wt/s6b/build/prove/s6l-pre.log |
| gate | PASS | 91.1 | 5ab2f434 | 5ab2f434 full PASS clean 2026-12-30T07:03:36+11:00 | /home/dave/dcc-wt/s6b/build/prove/s6l-gate.log |
| rg | PASS | 49.3 | 5ab2f434 | DIFF 19 (to classify): tests/tbug305.c g mac; tests/tbug305.c gline mac; tests/tcstbyte.c g mac | /home/dave/dcc-wt/s6b/build/prove/s6l-rg.log |
| rg-e1 | PASS | 49.3 | 5ab2f434 | DIFF 19 (to classify): tests/tbug305.c g mac; tests/tbug305.c gline mac; tests/tcstbyte.c g mac | /home/dave/dcc-wt/s6b/build/prove/s6l-rg-e1.log |
| rg-x | PASS | 36.2 | 5ab2f434 | DIFF 4 (to classify): /home/dave/dcc-plan/repro-s6/probes/b8.c g mac; /home/dave/dcc-plan/repro-s6/probes/b8.c gline mac; /home/dave/dcc-plan/repro-s6/probes/tbug305.c g mac | /home/dave/dcc-wt/s6b/build/prove/s6l-rg-x.log |
| fuzz | PASS | 301.4 | 5ab2f434 | BLK1:ok181,INVALID1,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s6b/build/prove/s6l-fuzz.log |
| perf | PASS | 0.0 | 5ab2f434 | 0 row(s) lowered, 3 appended: tnarenum tnarinit tcstbyte | /home/dave/dcc-wt/s6b/build/prove/s6l-perf.log |
| deadcode | PASS | 57.2 | 5ab2f434 | 2 entries (limit 2), list /home/dave/dcc-wt/s6b/build/prove/s6l-deadcode.txt | /home/dave/dcc-wt/s6b/build/prove/s6l-deadcode.log |
| verify | PASS | 57.3 | 5ab2f434 | VERIFY OK | /home/dave/dcc-wt/s6b/build/prove/s6l-verify.log |

`steps=9/9`
