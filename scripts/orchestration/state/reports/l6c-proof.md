# Proof PASS: l6c (/home/dave/dcc-wt/l6 ea1105c1)

head ea1105c1b0c151d5f017ed1dffe3d2737909f8cd, parent /home/dave/dcc-wt/l3, type fix, 2027-01-02 15:31:56

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | ea1105c1 | clean, main is an ancestor, ./dcc is v4.0.0-543-gea1105c1 | /home/dave/dcc-wt/l6/build/prove/l6c-pre.log |
| gate | PASS | 142.8 | ea1105c1 | ea1105c1 full PASS clean 2027-01-02T15:20:17+11:00 mint | /home/dave/dcc-wt/l6/build/prove/l6c-gate.log |
| rg | PASS | 97.2 | ea1105c1 | DIFF 25 (to classify): tests/tbug390.c g mac; tests/tbug390.c gline mac; tests/tbug390.c nonarrow mac | /home/dave/dcc-wt/l6/build/prove/l6c-rg.log |
| rg-e1 | PASS | 54.0 | ea1105c1 | DIFF 25 (to classify): tests/tbug390.c g mac; tests/tbug390.c gline mac; tests/tbug390.c nonarrow mac | /home/dave/dcc-wt/l6/build/prove/l6c-rg-e1.log |
| rg-x | PASS | 37.0 | ea1105c1 | RG PASS: 362 files x 5 modes identical (local 30% mint 33% bee 38%, 36s) | /home/dave/dcc-wt/l6/build/prove/l6c-rg-x.log |
| fuzz | PASS | 375.4 | ea1105c1 | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/l6/build/prove/l6c-fuzz.log |
| perf | PASS | 0.0 | ea1105c1 | 0 row(s) lowered, 7 appended: trowunk tbug351 trowtdp trowtd2 tbug390 tsizety tbug445 | /home/dave/dcc-wt/l6/build/prove/l6c-perf.log |
| deadcode | PASS | 73.1 | ea1105c1 | 2 entries (limit 2), list /home/dave/dcc-wt/l6/build/prove/l6c-deadcode.txt | /home/dave/dcc-wt/l6/build/prove/l6c-deadcode.log |
| verify | PASS | 61.7 | ea1105c1 | VERIFY OK | /home/dave/dcc-wt/l6/build/prove/l6c-verify.log |

`steps=9/9`
