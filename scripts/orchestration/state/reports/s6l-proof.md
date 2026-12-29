# Proof PASS: s6l (/home/dave/dcc-wt/s6b d719f4aa)

head d719f4aa8d486d9cc1deee5d262033b2239c3986, parent /home/dave/dcc-wt/s6, type fix, 2026-12-30 06:54:28

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | d719f4aa | clean, main is an ancestor, ./dcc is v4.0.0-448-gd719f4aa | /home/dave/dcc-wt/s6b/build/prove/s6l-pre.log |
| gate | PASS | 91.7 | d719f4aa | d719f4aa full PASS clean 2026-12-30T06:44:50+11:00 | /home/dave/dcc-wt/s6b/build/prove/s6l-gate.log |
| rg | PASS | 49.6 | d719f4aa | DIFF 19 (to classify): tests/tbug305.c g mac; tests/tbug305.c gline mac; tests/tcstbyte.c g mac | /home/dave/dcc-wt/s6b/build/prove/s6l-rg.log |
| rg-e1 | PASS | 49.8 | d719f4aa | DIFF 19 (to classify): tests/tbug305.c g mac; tests/tbug305.c gline mac; tests/tcstbyte.c g mac | /home/dave/dcc-wt/s6b/build/prove/s6l-rg-e1.log |
| rg-x | PASS | 36.4 | d719f4aa | DIFF 4 (to classify): /home/dave/dcc-plan/repro-s6/probes/b8.c g mac; /home/dave/dcc-plan/repro-s6/probes/b8.c gline mac; /home/dave/dcc-plan/repro-s6/probes/tbug305.c g mac | /home/dave/dcc-wt/s6b/build/prove/s6l-rg-x.log |
| fuzz | PASS | 327.8 | d719f4aa | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s6b/build/prove/s6l-fuzz.log |
| perf | PASS | 0.0 | d719f4aa | 0 row(s) lowered, 3 appended: tnarenum tnarinit tcstbyte | /home/dave/dcc-wt/s6b/build/prove/s6l-perf.log |
| deadcode | PASS | 56.9 | d719f4aa | 2 entries (limit 2), list /home/dave/dcc-wt/s6b/build/prove/s6l-deadcode.txt | /home/dave/dcc-wt/s6b/build/prove/s6l-deadcode.log |
| verify | PASS | 57.3 | d719f4aa | VERIFY OK | /home/dave/dcc-wt/s6b/build/prove/s6l-verify.log |

`steps=9/9`
