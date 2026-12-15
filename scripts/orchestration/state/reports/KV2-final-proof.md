# Proof FAIL: KV2-final (/home/dave/dcc-wt/kv2 ea798893)

head ea79889349076aeedb9fbd89b240db37df23434d, parent /home/dave/dcc-wt/kv2-par, type fix, 2026-12-13 18:08:53

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | ea798893 | clean, main is an ancestor, ./dcc is v4.0.0-228-gea798893 | /home/dave/dcc-wt/kv2/build/prove/KV2-final-pre.log |
| gate | PASS | 81.4 | ea798893 | ea798893 full PASS clean 2026-12-13T17:57:12+11:00 | /home/dave/dcc-wt/kv2/build/prove/KV2-final-gate.log |
| rg | PASS | 46.8 | ea798893 | DIFF 395 (to classify): tests/bint.c gline mac; tests/catalan.c gline mac; tests/catalan.c stk mac | /home/dave/dcc-wt/kv2/build/prove/KV2-final-rg.log |
| rg-e1 | PASS | 44.3 | ea798893 | DIFF 395 (to classify): tests/bint.c gline mac; tests/catalan.c gline mac; tests/catalan.c stk mac | /home/dave/dcc-wt/kv2/build/prove/KV2-final-rg-e1.log |
| rg-x | PASS | 224.1 | ea798893 | DIFF 1723 (to classify): /home/dave/dcc-plan/probe/S3p7c/mut/a000001.c gline mac; /home/dave/dcc-plan/probe/S3p7c/mut/a000005.c gline mac; /home/dave/dcc-plan/probe/S3p7c/mut/a000006.c gline mac | /home/dave/dcc-wt/kv2/build/prove/KV2-final-rg-x.log |
| fuzz | FAIL | 386.5 | ea798893 | fuzzsplit rc=0; BLK1: 251 programs, parent 200; BLK1: ok 212 outside the parent range 160-161; BLK2: 251 programs, parent 200; BLK1:ok212,INVALID1,limit-only38 BLK2:ok223,limit-only28 FRONT:ok34 | /home/dave/dcc-wt/kv2/build/prove/KV2-final-fuzz.log |
| perf | SKIP | 0 | ea798893 | not run: fuzz failed |  |
| deadcode | SKIP | 0 | ea798893 | not run: fuzz failed |  |
| verify | SKIP | 0 | ea798893 | not run: fuzz failed |  |

`steps=5/9`
