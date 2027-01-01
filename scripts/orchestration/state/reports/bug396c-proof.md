# Proof PASS: bug396c (/home/dave/dcc-wt/b396c ec13d725)

head ec13d7258dbe10697aa252088cd9c3e7565e83d3, parent /home/dave/dcc-wt/b396p, type fix, 2027-01-01 15:25:38

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | ec13d725 | clean, main is an ancestor, ./dcc is v4.0.0-486-gec13d725 | /home/dave/dcc-wt/b396c/build/prove/bug396c-pre.log |
| gate | PASS | 98.4 | ec13d725 | ec13d725 full PASS clean 2027-01-01T15:13:19+11:00 | /home/dave/dcc-wt/b396c/build/prove/bug396c-gate.log |
| rg | PASS | 81.3 | ec13d725 | DIFF 40 (to classify): tests/cpmenumd.c g mac; tests/cpmenumd.c gline mac; tests/mir-clobber/direnum3.c g mac | /home/dave/dcc-wt/b396c/build/prove/bug396c-rg.log |
| rg-e1 | PASS | 52.3 | ec13d725 | DIFF 41 (to classify): tests/cpmenumd.c g mac; tests/cpmenumd.c gline mac; tests/mir-clobber/direnum3.c g mac | /home/dave/dcc-wt/b396c/build/prove/bug396c-rg-e1.log |
| rg-x | PASS | 33.8 | ec13d725 | DIFF 34 (to classify): /home/dave/dcc-plan/repro-s6/probes/eba.c g mac; /home/dave/dcc-plan/repro-s6/probes/eba.c gline mac; /home/dave/dcc-plan/repro-s6/probes/ebs.c g mac | /home/dave/dcc-wt/b396c/build/prove/bug396c-rg-x.log |
| fuzz | PASS | 442.1 | ec13d725 | BLK1:ok181,INVALID1,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/b396c/build/prove/bug396c-fuzz.log |
| perf | PASS | 0.0 | ec13d725 | 0 row(s) lowered, 1 appended: tunusloc | /home/dave/dcc-wt/b396c/build/prove/bug396c-perf.log |
| deadcode | PASS | 66.0 | ec13d725 | 2 entries (limit 2), list /home/dave/dcc-wt/b396c/build/prove/bug396c-deadcode.txt | /home/dave/dcc-wt/b396c/build/prove/bug396c-deadcode.log |
| verify | PASS | 62.8 | ec13d725 | VERIFY OK | /home/dave/dcc-wt/b396c/build/prove/bug396c-verify.log |

`steps=9/9`
