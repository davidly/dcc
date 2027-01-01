# Proof PASS: bug396 (/home/dave/dcc-wt/b396 2a722a47)

head 2a722a4768188fdcc6be3cd18cad686e7fac1340, parent /home/dave/dcc-wt/b396p, type fix, 2027-01-01 14:53:55

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 2a722a47 | clean, main is an ancestor, ./dcc is v4.0.0-486-g2a722a47 | /home/dave/dcc-wt/b396/build/prove/bug396-pre.log |
| gate | PASS | 91.1 | 2a722a47 | 2a722a47 full PASS clean 2027-01-01T14:43:57+11:00 | /home/dave/dcc-wt/b396/build/prove/bug396-gate.log |
| rg | PASS | 49.7 | 2a722a47 | DIFF 40 (to classify): tests/cpmenumd.c g mac; tests/cpmenumd.c gline mac; tests/mir-clobber/direnum3.c g mac | /home/dave/dcc-wt/b396/build/prove/bug396-rg.log |
| rg-e1 | PASS | 46.0 | 2a722a47 | DIFF 40 (to classify): tests/cpmenumd.c g mac; tests/cpmenumd.c gline mac; tests/mir-clobber/direnum3.c g mac | /home/dave/dcc-wt/b396/build/prove/bug396-rg-e1.log |
| rg-x | PASS | 10.9 | 2a722a47 | DIFF 34 (to classify): /home/dave/dcc-plan/repro-s6/probes/eba.c g mac; /home/dave/dcc-plan/repro-s6/probes/eba.c gline mac; /home/dave/dcc-plan/repro-s6/probes/ebs.c g mac | /home/dave/dcc-wt/b396/build/prove/bug396-rg-x.log |
| fuzz | PASS | 390.3 | 2a722a47 | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/b396/build/prove/bug396-fuzz.log |
| perf | PASS | 0.0 | 2a722a47 | 0 row(s) lowered, 1 appended: tunusloc | /home/dave/dcc-wt/b396/build/prove/bug396-perf.log |
| deadcode | PASS | 49.8 | 2a722a47 | 2 entries (limit 2), list /home/dave/dcc-wt/b396/build/prove/bug396-deadcode.txt | /home/dave/dcc-wt/b396/build/prove/bug396-deadcode.log |
| verify | PASS | 51.4 | 2a722a47 | VERIFY OK | /home/dave/dcc-wt/b396/build/prove/bug396-verify.log |

`steps=9/9`
