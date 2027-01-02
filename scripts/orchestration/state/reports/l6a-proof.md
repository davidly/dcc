# Proof FAIL: l6a (/home/dave/dcc-wt/l6 e8d401d9)

head e8d401d9e1c430eb4a415908e03ab3324259bffa, parent /home/dave/dcc-wt/l3, type fix, 2027-01-02 14:28:53

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | e8d401d9 | clean, main is an ancestor, ./dcc is v4.0.0-542-ge8d401d9 | /home/dave/dcc-wt/l6/build/prove/l6a-pre.log |
| gate | FAIL | 124.5 | e8d401d9 | gate rc=1, gate-auto: full FAIL on bee in 123s (rc=1); history has no `full PASS clean` for e8d401d9 | /home/dave/dcc-wt/l6/build/prove/l6a-gate.log |
| rg | SKIP | 0 | e8d401d9 | not run: gate failed |  |
| rg-e1 | SKIP | 0 | e8d401d9 | not run: gate failed |  |
| rg-x | SKIP | 0 | e8d401d9 | not run: gate failed |  |
| fuzz | SKIP | 0 | e8d401d9 | not run: gate failed |  |
| perf | SKIP | 0 | e8d401d9 | not run: gate failed |  |
| deadcode | SKIP | 0 | e8d401d9 | not run: gate failed |  |
| verify | SKIP | 0 | e8d401d9 | not run: gate failed |  |

`steps=1/9`
