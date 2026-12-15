# Proof FAIL: tp1c (/home/dave/dcc-wt/tool1c 6e5a6e3b)

head 6e5a6e3be76d55c54b6148ff4759c66a4880b369, parent /home/dave/dcc-wt/tool1b, type refactor, 2026-12-10 14:32:27

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 6e5a6e3b | clean, main is an ancestor, ./dcc is v4.0.0-206-g6e5a6e3b | /home/dave/dcc-wt/tool1c/build/prove/tp1c-pre.log |
| gate | PASS | 84.2 | 6e5a6e3b | 6e5a6e3b full PASS clean 2026-12-10T14:31:14+11:00 bee | /home/dave/dcc-wt/tool1c/build/prove/tp1c-gate.log |
| rg | FAIL | 73.1 | 6e5a6e3b | 8 DIFF, 0 LEAK: RG FAIL: 8 difference(s) in 1004 files x 5 modes (bee 100%, 72s; logs /home/dave/dcc-wt/tool1c/build/rgsplit) | /home/dave/dcc-wt/tool1c/build/prove/tp1c-rg.log |
| rg-e1 | SKIP | 0 | 6e5a6e3b | not run: rg failed |  |
| perf | SKIP | 0 | 6e5a6e3b | not run: rg failed |  |
| verify | SKIP | 0 | 6e5a6e3b | not run: rg failed |  |

`steps=2/6`
