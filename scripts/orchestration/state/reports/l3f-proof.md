# Proof PASS: l3f (/home/dave/dcc-wt/l3n 7f5c67eb)

head 7f5c67eb3ddada0a5a38952aca9ecd6e529d8840, parent /home/dave/dcc-wt/par, type fix, 2027-01-02 17:09:45

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 7f5c67eb | clean, main is an ancestor, ./dcc is v4.0.0-545-g7f5c67eb | /home/dave/dcc-wt/l3n/build/prove/l3f-pre.log |
| gate | PASS | 113.1 | 7f5c67eb | 7f5c67eb full PASS clean 2027-01-02T16:58:01+11:00 | /home/dave/dcc-wt/l3n/build/prove/l3f-gate.log |
| rg | PASS | 56.8 | 7f5c67eb | DIFF 113 (to classify): tests/diagnostics/string-initializer-too-long-array.c g mac; tests/diagnostics/string-initializer-too-long-array.c gline mac; tests/diagnostics/warn-array-initializer-extents-ok.c g mac | /home/dave/dcc-wt/l3n/build/prove/l3f-rg.log |
| rg-e1 | PASS | 75.7 | 7f5c67eb | DIFF 113 (to classify): tests/diagnostics/string-initializer-too-long-array.c g mac; tests/diagnostics/string-initializer-too-long-array.c gline mac; tests/diagnostics/warn-array-initializer-extents-ok.c g mac | /home/dave/dcc-wt/l3n/build/prove/l3f-rg-e1.log |
| rg-x | PASS | 49.3 | 7f5c67eb | RG PASS: 362 files x 5 modes identical (local 40% mint 29% bee 32%, 49s) | /home/dave/dcc-wt/l3n/build/prove/l3f-rg-x.log |
| fuzz | PASS | 402.0 | 7f5c67eb | BLK1:ok181,INVALID1,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/l3n/build/prove/l3f-fuzz.log |
| perf | PASS | 0.0 | 7f5c67eb | 0 row(s) lowered, 7 appended: trowunk tbug351 trowtdp trowtd2 trowtd3 tbug449 tbug451 | /home/dave/dcc-wt/l3n/build/prove/l3f-perf.log |
| deadcode | PASS | 60.5 | 7f5c67eb | 2 entries (limit 2), list /home/dave/dcc-wt/l3n/build/prove/l3f-deadcode.txt | /home/dave/dcc-wt/l3n/build/prove/l3f-deadcode.log |
| verify | PASS | 59.7 | 7f5c67eb | VERIFY OK | /home/dave/dcc-wt/l3n/build/prove/l3f-verify.log |

`steps=9/9`
