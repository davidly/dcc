# Proof PASS: s6i (/home/dave/dcc-wt/s6-dead d7045a27)

head d7045a27b848ecba3ef284058495f3173e74b615, parent /home/dave/dcc-wt/s6-parent, type fix, 2026-12-29 22:00:17

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | d7045a27 | clean, main is an ancestor, ./dcc is v4.0.0-408-gd7045a27 | /home/dave/dcc-wt/s6-dead/build/prove/s6i-pre.log |
| gate | PASS | 102.4 | d7045a27 | d7045a27 full PASS clean 2026-12-29T21:50:10+11:00 dgbee | /home/dave/dcc-wt/s6-dead/build/prove/s6i-gate.log |
| rg | PASS | 51.4 | d7045a27 | RG PASS: 1139 files x 5 modes identical (local 26% mint 34% bee 41%, 51s) | /home/dave/dcc-wt/s6-dead/build/prove/s6i-rg.log |
| rg-e1 | PASS | 52.5 | d7045a27 | RG PASS: 1139 files x 5 modes identical (local 27% mint 34% bee 40%, 52s) | /home/dave/dcc-wt/s6-dead/build/prove/s6i-rg-e1.log |
| rg-x | PASS | 36.8 | d7045a27 | RG PASS: 362 files x 5 modes identical (local 28% mint 34% bee 38%, 36s) | /home/dave/dcc-wt/s6-dead/build/prove/s6i-rg-x.log |
| fuzz | PASS | 327.4 | d7045a27 | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s6-dead/build/prove/s6i-fuzz.log |
| perf | PASS | 0.0 | d7045a27 | 0 row(s) lowered, 0 appended | /home/dave/dcc-wt/s6-dead/build/prove/s6i-perf.log |
| deadcode | PASS | 66.8 | d7045a27 | 2 entries (limit 2), list /home/dave/dcc-wt/s6-dead/build/prove/s6i-deadcode.txt | /home/dave/dcc-wt/s6-dead/build/prove/s6i-deadcode.log |
| verify | PASS | 71.5 | d7045a27 | VERIFY OK | /home/dave/dcc-wt/s6-dead/build/prove/s6i-verify.log |

`steps=9/9`
