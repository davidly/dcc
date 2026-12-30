# Proof PASS: typesold (/home/dave/dcc-wt/tyo b23a5896)

head b23a5896f68c825596c35ba5154772ac0760ae6b, parent /home/dave/dcc-wt/typ, type fix, 2026-12-30 16:01:27

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | b23a5896 | clean, 4a3fb49f203337e096bb631d919514f6ab79b799 is an ancestor, ./dcc is v4.0.0-469-gb23a5896 | /home/dave/dcc-wt/tyo/build/prove/typesold-pre.log |
| gate | PASS | 77.2 | b23a5896 | b23a5896 full PASS clean 2026-12-30T15:51:35+11:00 | /home/dave/dcc-wt/tyo/build/prove/typesold-gate.log |
| rg | PASS | 60.2 | b23a5896 | DIFF 5 (to classify): tests/tarrderf.c g mac; tests/tarrderf.c gline mac; tests/tarrderf.c nonarrow mac | /home/dave/dcc-wt/tyo/build/prove/typesold-rg.log |
| rg-e1 | PASS | 59.4 | b23a5896 | DIFF 5 (to classify): tests/tarrderf.c g mac; tests/tarrderf.c gline mac; tests/tarrderf.c nonarrow mac | /home/dave/dcc-wt/tyo/build/prove/typesold-rg-e1.log |
| rg-x | PASS | 37.0 | b23a5896 | RG PASS: 362 files x 5 modes identical (local 33% mint 31% bee 35%, 36s) | /home/dave/dcc-wt/tyo/build/prove/typesold-rg-x.log |
| fuzz | PASS | 314.6 | b23a5896 | BLK1:ok181,INVALID1,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/tyo/build/prove/typesold-fuzz.log |
| perf | PASS | 0.0 | b23a5896 | 0 row(s) lowered, 3 appended: tarrderf tbccache tbcfree | /home/dave/dcc-wt/tyo/build/prove/typesold-perf.log |
| deadcode | PASS | 62.1 | b23a5896 | 2 entries (limit 2), list /home/dave/dcc-wt/tyo/build/prove/typesold-deadcode.txt | /home/dave/dcc-wt/tyo/build/prove/typesold-deadcode.log |
| verify | PASS | 58.4 | b23a5896 | VERIFY OK | /home/dave/dcc-wt/tyo/build/prove/typesold-verify.log |

`steps=9/9`
