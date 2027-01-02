# Proof PASS: l3c (/home/dave/dcc-wt/l3 8a6e6657)

head 8a6e66571da78022bbfb00972174fef79701f589, parent /home/dave/dcc-wt/par, type fix, 2027-01-02 15:11:47

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 8a6e6657 | clean, main is an ancestor, ./dcc is v4.0.0-542-g8a6e6657 | /home/dave/dcc-wt/l3/build/prove/l3c-pre.log |
| gate | PASS | 125.7 | 8a6e6657 | 8a6e6657 full PASS clean 2027-01-02T15:01:56+11:00 dgbee | /home/dave/dcc-wt/l3/build/prove/l3c-gate.log |
| rg | PASS | 51.5 | 8a6e6657 | DIFF 50 (to classify): tests/tbug351.c g mac; tests/tbug351.c gline mac; tests/tbug351.c nonarrow mac | /home/dave/dcc-wt/l3/build/prove/l3c-rg.log |
| rg-e1 | PASS | 50.8 | 8a6e6657 | DIFF 50 (to classify): tests/tbug351.c g mac; tests/tbug351.c gline mac; tests/tbug351.c nonarrow mac | /home/dave/dcc-wt/l3/build/prove/l3c-rg-e1.log |
| rg-x | PASS | 37.3 | 8a6e6657 | RG PASS: 362 files x 5 modes identical (local 28% mint 31% bee 41%, 37s) | /home/dave/dcc-wt/l3/build/prove/l3c-rg-x.log |
| fuzz | PASS | 329.8 | 8a6e6657 | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/l3/build/prove/l3c-fuzz.log |
| perf | PASS | 0.0 | 8a6e6657 | 0 row(s) lowered, 4 appended: trowunk tbug351 trowtdp trowtd2 | /home/dave/dcc-wt/l3/build/prove/l3c-perf.log |
| deadcode | PASS | 61.2 | 8a6e6657 | 2 entries (limit 2), list /home/dave/dcc-wt/l3/build/prove/l3c-deadcode.txt | /home/dave/dcc-wt/l3/build/prove/l3c-deadcode.log |
| verify | PASS | 60.0 | 8a6e6657 | VERIFY OK | /home/dave/dcc-wt/l3/build/prove/l3c-verify.log |

`steps=9/9`
