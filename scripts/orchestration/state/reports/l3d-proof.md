# Proof PASS: l3d (/home/dave/dcc-wt/l3n a96ee991)

head a96ee9919a9bd76fd9ef818fb56b334b2ee0f498, parent /home/dave/dcc-wt/par, type fix, 2027-01-02 16:34:22

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | a96ee991 | clean, main is an ancestor, ./dcc is v4.0.0-544-ga96ee991 | /home/dave/dcc-wt/l3n/build/prove/l3d-pre.log |
| gate | PASS | 126.0 | a96ee991 | a96ee991 full PASS clean 2027-01-02T16:22:53+11:00 dgbee | /home/dave/dcc-wt/l3n/build/prove/l3d-gate.log |
| rg | PASS | 51.8 | a96ee991 | DIFF 80 (to classify): tests/tbug351.c g mac; tests/tbug351.c gline mac; tests/tbug351.c nonarrow mac | /home/dave/dcc-wt/l3n/build/prove/l3d-rg.log |
| rg-e1 | PASS | 52.4 | a96ee991 | DIFF 80 (to classify): tests/tbug351.c g mac; tests/tbug351.c gline mac; tests/tbug351.c nonarrow mac | /home/dave/dcc-wt/l3n/build/prove/l3d-rg-e1.log |
| rg-x | PASS | 37.5 | a96ee991 | RG PASS: 362 files x 5 modes identical (local 27% mint 34% bee 39%, 37s) | /home/dave/dcc-wt/l3n/build/prove/l3d-rg-x.log |
| fuzz | PASS | 385.1 | a96ee991 | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/l3n/build/prove/l3d-fuzz.log |
| perf | PASS | 0.0 | a96ee991 | 0 row(s) lowered, 6 appended: trowunk tbug351 trowtdp trowtd2 trowtd3 tbug449 | /home/dave/dcc-wt/l3n/build/prove/l3d-perf.log |
| deadcode | PASS | 75.9 | a96ee991 | 2 entries (limit 2), list /home/dave/dcc-wt/l3n/build/prove/l3d-deadcode.txt | /home/dave/dcc-wt/l3n/build/prove/l3d-deadcode.log |
| verify | PASS | 85.5 | a96ee991 | VERIFY OK | /home/dave/dcc-wt/l3n/build/prove/l3d-verify.log |

`steps=9/9`
