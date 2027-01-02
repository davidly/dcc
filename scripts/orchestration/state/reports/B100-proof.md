# Proof PASS: B100 (/home/dave/dcc-wt/astb 9353204f)

head 9353204fcbd5f0aefa55612b5daae2b8368258d3, parent /home/dave/dcc-wt/astbt, type fix, 2027-01-02 22:53:49

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 13.8 | 9353204f | clean, main is an ancestor, rebuilt ./dcc (v4.0.0-558-g9353204f) | /home/dave/dcc-wt/astb/build/prove/B100-pre.log |
| gate | PASS | 87.5 | 9353204f | 9353204f full PASS clean 2027-01-02T22:35:05+11:00 | /home/dave/dcc-wt/astb/build/prove/B100-gate.log |
| rg | PASS | 48.0 | 9353204f | RG PASS: 1223 files x 5 modes identical (local 100%, 47s) | /home/dave/dcc-wt/astb/build/prove/B100-rg.log |
| rg-e1 | PASS | 48.1 | 9353204f | RG PASS: 1223 files x 5 modes identical (local 100%, 48s) | /home/dave/dcc-wt/astb/build/prove/B100-rg-e1.log |
| rg-x | PASS | 305.2 | 9353204f | DIFF 96 (to classify): /home/dave/dcc-plan/repro-s6/probes/a02.c g mac; /home/dave/dcc-wt/scratch-ast100/pairs/e0349.c g mac; /home/dave/dcc-wt/scratch-ast100/pairs/e0349.c gline mac | /home/dave/dcc-wt/astb/build/prove/B100-rg-x.log |
| fuzz | PASS | 621.7 | 9353204f | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/astb/build/prove/B100-fuzz.log |
| perf | PASS | 0.0 | 9353204f | 2 row(s) lowered: tstrcall tnestfp, 2 appended: tearlyb tenumscp | /home/dave/dcc-wt/astb/build/prove/B100-perf.log |
| deadcode | PASS | 50.2 | 9353204f | 2 entries (limit 2), list /home/dave/dcc-wt/astb/build/prove/B100-deadcode.txt | /home/dave/dcc-wt/astb/build/prove/B100-deadcode.log |
| verify | PASS | 50.5 | 9353204f | VERIFY OK | /home/dave/dcc-wt/astb/build/prove/B100-verify.log |

`steps=9/9`
