# Proof FAIL: KV1 (/home/dave/dcc-wt/kv1 9bef49fb)

head 9bef49fb4af058ab7649fcd0e717a9dbdc8784f8, parent /home/dave/dcc-wt/s3p7g-base, type refactor, 2026-12-12 12:14:13

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 18.4 | 9bef49fb | clean, main is an ancestor, rebuilt ./dcc (v4.0.0-225-g9bef49fb) | /home/dave/dcc-wt/kv1/build/prove/KV1-pre.log |
| gate | PASS | 180.0 | 9bef49fb | 9bef49fb full PASS clean 2026-12-12T11:51:02+11:00 | /home/dave/dcc-wt/kv1/build/prove/KV1-gate.log |
| rg | PASS | 45.7 | 9bef49fb | RG PASS: 1015 files x 5 modes identical (local 100%, 45s) | /home/dave/dcc-wt/kv1/build/prove/KV1-rg.log |
| rg-e1 | PASS | 45.0 | 9bef49fb | RG PASS: 1015 files x 5 modes identical (local 100%, 44s) | /home/dave/dcc-wt/kv1/build/prove/KV1-rg-e1.log |
| rg-x | PASS | 510.0 | 9bef49fb | RG PASS: 2502 files x 5 modes identical (local 100%, 509s) | /home/dave/dcc-wt/kv1/build/prove/KV1-rg-x.log |
| fuzz | FAIL | 790.8 | 9bef49fb | fuzzsplit rc=0; BLK1: 217 programs, parent 200; BLK1: ok 179 outside the parent range 160-161; BLK2: 217 programs, parent 200; BLK1:ok179,limit-only38 BLK2:ok190,limit-only27 FRONT:ok34 | /home/dave/dcc-wt/kv1/build/prove/KV1-fuzz.log |
| perf | SKIP | 0 | 9bef49fb | not run: fuzz failed |  |
| deadcode | SKIP | 0 | 9bef49fb | not run: fuzz failed |  |
| verify | SKIP | 0 | 9bef49fb | not run: fuzz failed |  |

`steps=5/9`
