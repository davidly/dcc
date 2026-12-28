# Proof FAIL: s4e (/home/dave/dcc-wt/s4e c1817f23)

head c1817f230de198015c5aab9938c96a6d53bdfb4c, parent /home/dave/dcc-wt/s4d-par, type fix, 2026-12-28 14:28:46

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | c1817f23 | clean, f94166e9 is an ancestor, ./dcc is v4.0.0-261-gc1817f23 | /home/dave/dcc-wt/s4e/build/prove/s4e-pre.log |
| gate | FAIL | 70.3 | c1817f23 | gate rc=1, gate-auto: full FAIL on local in 68s (rc=1); history has no `full PASS clean` for c1817f23 | /home/dave/dcc-wt/s4e/build/prove/s4e-gate.log |
| rg | PASS | 41.4 | c1817f23 | DIFF 86 (to classify): tests/diagnostics/too-many-array-dimensions.c g mac; tests/diagnostics/too-many-array-dimensions.c gline mac; tests/diagnostics/too-many-array-dimensions.c nonarrow mac | /home/dave/dcc-wt/s4e/build/prove/s4e-rg.log |
| rg-e1 | PASS | 46.5 | c1817f23 | DIFF 86 (to classify): tests/diagnostics/too-many-array-dimensions.c g mac; tests/diagnostics/too-many-array-dimensions.c gline mac; tests/diagnostics/too-many-array-dimensions.c nonarrow mac | /home/dave/dcc-wt/s4e/build/prove/s4e-rg-e1.log |
| rg-x | PASS | 53.1 | c1817f23 | DIFF 868 (to classify): /home/dave/dcc-plan/probe/s4d/gen6/g00000.c g mac; /home/dave/dcc-plan/probe/s4d/gen6/g00000.c gline mac; /home/dave/dcc-plan/probe/s4d/gen6/g00000.c nonarrow mac | /home/dave/dcc-wt/s4e/build/prove/s4e-rg-x.log |
| fuzz | FAIL | 345.6 | c1817f23 | fuzzsplit rc=0; BLK1: 251 programs, parent 200; BLK1: limit-only 37 outside the parent range 38-39; BLK1: ok 213 outside the parent range 160-161; BLK1:ok213,INVALID1,limit-only37 BLK2:ok223,limit-only28 FLT:ok169,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s4e/build/prove/s4e-fuzz.log |
| perf | PASS | 0.0 | c1817f23 | 0 changed, 4 appended: "tblkpar" "tforhid" "tscanfrm" "ttagmem" | /home/dave/dcc-wt/s4e/build/prove/s4e-perf.log |
| deadcode | PASS | 49.6 | c1817f23 | 102 entries (limit 103), list /home/dave/dcc-wt/s4e/build/prove/s4e-deadcode.txt | /home/dave/dcc-wt/s4e/build/prove/s4e-deadcode.log |
| verify | FAIL | 49.5 | c1817f23 | VERIFY FAIL: gate | /home/dave/dcc-wt/s4e/build/prove/s4e-verify.log |

`steps=6/9`
