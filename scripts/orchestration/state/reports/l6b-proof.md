# Proof PASS: l6b (/home/dave/dcc-wt/l6 7b523cc2)

head 7b523cc24d1fc3a0155f01dde8eb1ce965aedaaf, parent /home/dave/dcc-wt/l3, type fix, 2027-01-02 14:42:46

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 7b523cc2 | clean, main is an ancestor, ./dcc is v4.0.0-542-g7b523cc2 | /home/dave/dcc-wt/l6/build/prove/l6b-pre.log |
| gate | PASS | 125.1 | 7b523cc2 | 7b523cc2 full PASS clean 2027-01-02T14:32:26+11:00 | /home/dave/dcc-wt/l6/build/prove/l6b-gate.log |
| rg | PASS | 50.2 | 7b523cc2 | DIFF 20 (to classify): tests/tbug390.c g mac; tests/tbug390.c gline mac; tests/tbug390.c nonarrow mac | /home/dave/dcc-wt/l6/build/prove/l6b-rg.log |
| rg-e1 | PASS | 50.4 | 7b523cc2 | DIFF 20 (to classify): tests/tbug390.c g mac; tests/tbug390.c gline mac; tests/tbug390.c nonarrow mac | /home/dave/dcc-wt/l6/build/prove/l6b-rg-e1.log |
| rg-x | PASS | 37.4 | 7b523cc2 | RG PASS: 362 files x 5 modes identical (local 32% mint 30% bee 38%, 37s) | /home/dave/dcc-wt/l6/build/prove/l6b-rg-x.log |
| fuzz | PASS | 352.3 | 7b523cc2 | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/l6/build/prove/l6b-fuzz.log |
| perf | PASS | 0.0 | 7b523cc2 | 0 row(s) lowered, 5 appended: trowunk tbug351 trowtdp tbug390 tsizety | /home/dave/dcc-wt/l6/build/prove/l6b-perf.log |
| deadcode | PASS | 64.0 | 7b523cc2 | 2 entries (limit 2), list /home/dave/dcc-wt/l6/build/prove/l6b-deadcode.txt | /home/dave/dcc-wt/l6/build/prove/l6b-deadcode.log |
| verify | PASS | 65.5 | 7b523cc2 | VERIFY OK | /home/dave/dcc-wt/l6/build/prove/l6b-verify.log |

`steps=9/9`
