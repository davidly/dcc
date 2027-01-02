# Proof PASS: l3a (/home/dave/dcc-wt/l3 0c9fa19d)

head 0c9fa19d14dd3861d82f0fd77c03dc29c92677d8, parent /home/dave/dcc-wt/par, type fix, 2027-01-02 13:35:56

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 0c9fa19d | clean, main is an ancestor, ./dcc is v4.0.0-540-g0c9fa19d | /home/dave/dcc-wt/l3/build/prove/l3a-pre.log |
| gate | PASS | 106.5 | 0c9fa19d | 0c9fa19d full PASS clean 2027-01-02T13:26:39+11:00 dgbee | /home/dave/dcc-wt/l3/build/prove/l3a-gate.log |
| rg | PASS | 47.6 | 0c9fa19d | DIFF 15 (to classify): tests/trowunk.c g err; tests/trowunk.c g mac; tests/trowunk.c g rc | /home/dave/dcc-wt/l3/build/prove/l3a-rg.log |
| rg-e1 | PASS | 49.5 | 0c9fa19d | DIFF 15 (to classify): tests/trowunk.c g err; tests/trowunk.c g mac; tests/trowunk.c g rc | /home/dave/dcc-wt/l3/build/prove/l3a-rg-e1.log |
| rg-x | PASS | 37.1 | 0c9fa19d | RG PASS: 362 files x 5 modes identical (local 37% mint 29% bee 34%, 36s) | /home/dave/dcc-wt/l3/build/prove/l3a-rg-x.log |
| fuzz | PASS | 318.6 | 0c9fa19d | BLK1:ok181,INVALID1,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/l3/build/prove/l3a-fuzz.log |
| perf | PASS | 0.0 | 0c9fa19d | 0 row(s) lowered, 1 appended: trowunk | /home/dave/dcc-wt/l3/build/prove/l3a-perf.log |
| deadcode | PASS | 51.6 | 0c9fa19d | 2 entries (limit 2), list /home/dave/dcc-wt/l3/build/prove/l3a-deadcode.txt | /home/dave/dcc-wt/l3/build/prove/l3a-deadcode.log |
| verify | PASS | 52.2 | 0c9fa19d | VERIFY OK | /home/dave/dcc-wt/l3/build/prove/l3a-verify.log |

`steps=9/9`
