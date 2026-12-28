# Proof PASS: s6nar (/home/dave/dcc-wt/s6 d60dccc3)

head d60dccc377334571940ed9e2995ab6b5e714bc32, parent /home/dave/dcc-wt/s6-parent, type fix, 2026-12-29 09:17:52

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | d60dccc3 | clean, main is an ancestor, ./dcc is v4.0.0-347-gd60dccc3 | /home/dave/dcc-wt/s6/build/prove/s6nar-pre.log |
| gate | PASS | 95.5 | d60dccc3 | d60dccc3 full PASS clean 2026-12-29T09:08:40+11:00 | /home/dave/dcc-wt/s6/build/prove/s6nar-gate.log |
| rg | PASS | 46.8 | d60dccc3 | DIFF 4 (to classify): tests/tnarsz.c g mac; tests/tnarsz.c gline mac; tests/tnarsz.c plain mac | /home/dave/dcc-wt/s6/build/prove/s6nar-rg.log |
| rg-e1 | PASS | 47.5 | d60dccc3 | DIFF 4 (to classify): tests/tnarsz.c g mac; tests/tnarsz.c gline mac; tests/tnarsz.c plain mac | /home/dave/dcc-wt/s6/build/prove/s6nar-rg-e1.log |
| rg-x | PASS | 31.1 | d60dccc3 | DIFF 4 (to classify): /home/dave/dcc-wt/scratch-s6/extra/szscope.c g mac; /home/dave/dcc-wt/scratch-s6/extra/szscope.c gline mac; /home/dave/dcc-wt/scratch-s6/extra/szscope.c plain mac | /home/dave/dcc-wt/s6/build/prove/s6nar-rg-x.log |
| fuzz | PASS | 308.0 | d60dccc3 | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s6/build/prove/s6nar-fuzz.log |
| perf | PASS | 0.0 | d60dccc3 | 0 changed, 1 appended: "tnarsz" | /home/dave/dcc-wt/s6/build/prove/s6nar-perf.log |
| deadcode | PASS | 58.8 | d60dccc3 | 102 entries (limit 103), list /home/dave/dcc-wt/s6/build/prove/s6nar-deadcode.txt | /home/dave/dcc-wt/s6/build/prove/s6nar-deadcode.log |
| verify | PASS | 59.0 | d60dccc3 | VERIFY OK | /home/dave/dcc-wt/s6/build/prove/s6nar-verify.log |

`steps=9/9`
