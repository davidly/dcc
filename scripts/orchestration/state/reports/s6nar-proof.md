# Proof PASS: s6nar (/home/dave/dcc-wt/s6b 2dc20f64)

head 2dc20f645cb00583fab1eec72b2d5bfe0067917b, parent /home/dave/dcc-wt/s6, type fix, 2026-12-30 09:15:21

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 2dc20f64 | clean, 2dc20f645cb00583fab1eec72b2d5bfe0067917b is an ancestor, ./dcc is v4.0.0-451-g2dc20f64 | /home/dave/dcc-wt/s6b/build/prove/s6nar-pre.log |
| gate | PASS | 92.9 | 2dc20f64 | 2dc20f64 full PASS clean 2026-12-30T09:05:52+11:00 | /home/dave/dcc-wt/s6b/build/prove/s6nar-gate.log |
| rg | PASS | 53.5 | 2dc20f64 | DIFF 36 (to classify): tests/tcaslv.c g mac; tests/tcaslv.c gline mac; tests/tcaslv.c plain mac | /home/dave/dcc-wt/s6b/build/prove/s6nar-rg.log |
| rg-e1 | PASS | 48.9 | 2dc20f64 | DIFF 36 (to classify): tests/tcaslv.c g mac; tests/tcaslv.c gline mac; tests/tcaslv.c plain mac | /home/dave/dcc-wt/s6b/build/prove/s6nar-rg-e1.log |
| rg-x | PASS | 36.0 | 2dc20f64 | RG PASS: 362 files x 5 modes identical (local 37% mint 30% bee 33%, 35s) | /home/dave/dcc-wt/s6b/build/prove/s6nar-rg-x.log |
| fuzz | PASS | 315.4 | 2dc20f64 | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s6b/build/prove/s6nar-fuzz.log |
| perf | PASS | 0.0 | 2dc20f64 | 0 row(s) lowered, 0 appended | /home/dave/dcc-wt/s6b/build/prove/s6nar-perf.log |
| deadcode | PASS | 57.3 | 2dc20f64 | 2 entries (limit 2), list /home/dave/dcc-wt/s6b/build/prove/s6nar-deadcode.txt | /home/dave/dcc-wt/s6b/build/prove/s6nar-deadcode.log |
| verify | PASS | 57.4 | 2dc20f64 | VERIFY OK | /home/dave/dcc-wt/s6b/build/prove/s6nar-verify.log |

`steps=9/9`
