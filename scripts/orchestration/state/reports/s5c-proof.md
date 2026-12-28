# Proof PASS: s5c (/home/dave/dcc-wt/s5c 9c0d2c3c)

head 9c0d2c3c035ade308c8494f2e150c717c716e58d, parent /home/dave/dcc-wt/s5c-parent, type fix, 2026-12-29 07:56:56

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 9c0d2c3c | clean, main is an ancestor, ./dcc is v4.0.0-343-g9c0d2c3c | /home/dave/dcc-wt/s5c/build/prove/s5c-pre.log |
| gate | PASS | 71.1 | 9c0d2c3c | 9c0d2c3c full PASS clean 2026-12-29T07:49:25+11:00 | /home/dave/dcc-wt/s5c/build/prove/s5c-gate.log |
| rg | PASS | 47.9 | 9c0d2c3c | DIFF 70 (to classify): tests/tanonsz.c g err; tests/tanonsz.c g mac; tests/tanonsz.c g rc | /home/dave/dcc-wt/s5c/build/prove/s5c-rg.log |
| fuzz | PASS | 303.7 | 9c0d2c3c | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s5c/build/prove/s5c-fuzz.log |
| perf | PASS | 0.0 | 9c0d2c3c | 0 changed, 0 appended | /home/dave/dcc-wt/s5c/build/prove/s5c-perf.log |
| deadcode | PASS | 49.6 | 9c0d2c3c | 102 entries (limit 103), list /home/dave/dcc-wt/s5c/build/prove/s5c-deadcode.txt | /home/dave/dcc-wt/s5c/build/prove/s5c-deadcode.log |
| verify | PASS | 49.9 | 9c0d2c3c | VERIFY OK | /home/dave/dcc-wt/s5c/build/prove/s5c-verify.log |

`steps=7/7`
