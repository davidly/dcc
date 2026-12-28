# Proof PASS: s4h (/home/dave/dcc-wt/s4h c6f3cfce)

head c6f3cfce2209488c825abdd183ff05c4797a037b, parent /home/dave/dcc-wt/s4h-base, type fix, 2026-12-28 23:13:38

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 13.7 | c6f3cfce | clean, main is an ancestor, rebuilt ./dcc (v4.0.0-301-gc6f3cfce) | /home/dave/dcc-wt/s4h/build/prove/s4h-pre.log |
| gate | PASS | 75.2 | c6f3cfce | c6f3cfce full PASS clean 2026-12-28T23:06:46+11:00 | /home/dave/dcc-wt/s4h/build/prove/s4h-gate.log |
| rg | PASS | 45.6 | c6f3cfce | DIFF 440 (to classify): tests/fact.c g mac; tests/fileops.c g mac; tests/spsmash.c g mac | /home/dave/dcc-wt/s4h/build/prove/s4h-rg.log |
| rg-e1 | PASS | 46.1 | c6f3cfce | DIFF 440 (to classify): tests/fact.c g mac; tests/fileops.c g mac; tests/spsmash.c g mac | /home/dave/dcc-wt/s4h/build/prove/s4h-rg-e1.log |
| fuzz | PASS | 319.9 | c6f3cfce | BLK1:ok171,INVALID1,limit-only28 BLK2:ok183,limit-only17 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s4h/build/prove/s4h-fuzz.log |
| perf | PASS | 0.0 | c6f3cfce | 0 changed, 16 appended: "tbug170" "tbug176" "tbug177" "tbug197" "tbug199" "tbug273" | /home/dave/dcc-wt/s4h/build/prove/s4h-perf.log |
| verify | PASS | 0.1 | c6f3cfce | VERIFY OK | /home/dave/dcc-wt/s4h/build/prove/s4h-verify.log |

`steps=7/7`
