# Proof PASS: step383 (/home/dave/dcc-wt/ty e643c785)

head e643c78547ce1a1ee9f2adc63edd8a242d2b9978, parent /home/dave/dcc-wt/typ, type fix, 2026-12-30 12:43:30

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | e643c785 | clean, b9514fcdc219075704c1d58a5736fb6226a6b7c2 is an ancestor, ./dcc is v4.0.0-462-ge643c785 | /home/dave/dcc-wt/ty/build/prove/step383-pre.log |
| gate | PASS | 88.6 | e643c785 | e643c785 full PASS clean 2026-12-30T12:31:38+11:00 | /home/dave/dcc-wt/ty/build/prove/step383-gate.log |
| rg | PASS | 48.4 | e643c785 | DIFF 4 (to classify): tests/tptrstep.c gline mac; tests/tptrstep.c nonarrow mac; tests/tptrstep.c plain mac | /home/dave/dcc-wt/ty/build/prove/step383-rg.log |
| rg-e1 | PASS | 47.1 | e643c785 | DIFF 4 (to classify): tests/tptrstep.c gline mac; tests/tptrstep.c nonarrow mac; tests/tptrstep.c plain mac | /home/dave/dcc-wt/ty/build/prove/step383-rg-e1.log |
| rg-x | PASS | 35.5 | e643c785 | RG PASS: 362 files x 5 modes identical (local 38% mint 30% bee 33%, 35s) | /home/dave/dcc-wt/ty/build/prove/step383-rg-x.log |
| fuzz | PASS | 430.4 | e643c785 | BLK1:ok181,INVALID1,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/ty/build/prove/step383-fuzz.log |
| perf | PASS | 0.1 | e643c785 | 0 row(s) lowered, 1 appended: tptrstep | /home/dave/dcc-wt/ty/build/prove/step383-perf.log |
| deadcode | PASS | 65.7 | e643c785 | 2 entries (limit 2), list /home/dave/dcc-wt/ty/build/prove/step383-deadcode.txt | /home/dave/dcc-wt/ty/build/prove/step383-deadcode.log |
| verify | PASS | 84.1 | e643c785 | VERIFY OK | /home/dave/dcc-wt/ty/build/prove/step383-verify.log |

`steps=9/9`
