# Proof PASS: types1 (/home/dave/dcc-wt/ty df246def)

head df246defa1796c06bda28d9c04dab6c39ab4a304, parent /home/dave/dcc-wt/typ, type fix, 2026-12-30 10:08:59

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | df246def | clean, c34d8f3a79b9cd820616bb8f7cc867d5e33ecd6f is an ancestor, ./dcc is v4.0.0-460-gdf246def | /home/dave/dcc-wt/ty/build/prove/types1-pre.log |
| gate | PASS | 85.7 | df246def | df246def full PASS clean 2026-12-30T09:59:50+11:00 | /home/dave/dcc-wt/ty/build/prove/types1-gate.log |
| rg | PASS | 56.3 | df246def | DIFF 15 (to classify): tests/diagnostics/too-many-structs.c g err; tests/diagnostics/too-many-structs.c g mac; tests/diagnostics/too-many-structs.c g rc | /home/dave/dcc-wt/ty/build/prove/types1-rg.log |
| rg-e1 | PASS | 50.1 | df246def | DIFF 15 (to classify): tests/diagnostics/too-many-structs.c g err; tests/diagnostics/too-many-structs.c g mac; tests/diagnostics/too-many-structs.c g rc | /home/dave/dcc-wt/ty/build/prove/types1-rg-e1.log |
| rg-x | PASS | 35.8 | df246def | RG PASS: 362 files x 5 modes identical (local 35% mint 31% bee 34%, 35s) | /home/dave/dcc-wt/ty/build/prove/types1-rg-x.log |
| fuzz | PASS | 306.6 | df246def | BLK1:ok181,INVALID1,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/ty/build/prove/types1-fuzz.log |
| perf | PASS | 0.0 | df246def | 0 row(s) lowered, 1 appended: tstru255 | /home/dave/dcc-wt/ty/build/prove/types1-perf.log |
| deadcode | PASS | 49.9 | df246def | 2 entries (limit 2), list /home/dave/dcc-wt/ty/build/prove/types1-deadcode.txt | /home/dave/dcc-wt/ty/build/prove/types1-deadcode.log |
| verify | PASS | 50.3 | df246def | VERIFY OK | /home/dave/dcc-wt/ty/build/prove/types1-verify.log |

`steps=9/9`
