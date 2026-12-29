# Proof FAIL: s6h (/home/dave/dcc-wt/s6-m2 5c155e09)

head 5c155e0973f7746c0ddbcf15f6c5b075aef5f379, parent /home/dave/dcc-wt/s6-dead, type fix, 2026-12-29 21:43:13

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 5c155e09 | clean, main is an ancestor, ./dcc is v4.0.0-419-g5c155e09 | /home/dave/dcc-wt/s6-m2/build/prove/s6h-pre.log |
| gate | FAIL | 102.4 | 5c155e09 | gate rc=1, gate-auto: full FAIL on bee in 101s (rc=1); history has no `full PASS clean` for 5c155e09 | /home/dave/dcc-wt/s6-m2/build/prove/s6h-gate.log |
| rg | SKIP | 0 | 5c155e09 | not run: gate failed |  |
| rg-e1 | SKIP | 0 | 5c155e09 | not run: gate failed |  |
| rg-x | SKIP | 0 | 5c155e09 | not run: gate failed |  |
| fuzz | SKIP | 0 | 5c155e09 | not run: gate failed |  |
| perf | SKIP | 0 | 5c155e09 | not run: gate failed |  |
| deadcode | SKIP | 0 | 5c155e09 | not run: gate failed |  |
| verify | SKIP | 0 | 5c155e09 | not run: gate failed |  |

`steps=1/9`
