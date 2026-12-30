# Proof PASS: types2a (/home/dave/dcc-wt/tyd a74985b4)

head a74985b4364a3d6bf7266e0e03e4009bcbb9ae10, parent /home/dave/dcc-wt/typ, type fix, 2026-12-30 13:12:24

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | a74985b4 | clean, 550e281285b52dd1fd06cf7c1ecf851b15c37628 is an ancestor, ./dcc is v4.0.0-464-ga74985b4 | /home/dave/dcc-wt/tyd/build/prove/types2a-pre.log |
| gate | PASS | 98.4 | a74985b4 | a74985b4 full PASS clean 2026-12-30T13:02:47+11:00 | /home/dave/dcc-wt/tyd/build/prove/types2a-gate.log |
| rg | PASS | 54.6 | a74985b4 | DIFF 45 (to classify): tests/tdeclist.c g err; tests/tdeclist.c g mac; tests/tdeclist.c g rc | /home/dave/dcc-wt/tyd/build/prove/types2a-rg.log |
| rg-e1 | PASS | 50.2 | a74985b4 | DIFF 45 (to classify): tests/tdeclist.c g err; tests/tdeclist.c g mac; tests/tdeclist.c g rc | /home/dave/dcc-wt/tyd/build/prove/types2a-rg-e1.log |
| rg-x | PASS | 36.3 | a74985b4 | RG PASS: 362 files x 5 modes identical (local 36% mint 30% bee 34%, 36s) | /home/dave/dcc-wt/tyd/build/prove/types2a-rg-x.log |
| fuzz | PASS | 313.3 | a74985b4 | BLK1:ok181,INVALID1,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/tyd/build/prove/types2a-fuzz.log |
| perf | PASS | 0.0 | a74985b4 | 0 row(s) lowered, 3 appended: tdeclist tfpdecl tgdeclst | /home/dave/dcc-wt/tyd/build/prove/types2a-perf.log |
| deadcode | PASS | 56.9 | a74985b4 | 2 entries (limit 2), list /home/dave/dcc-wt/tyd/build/prove/types2a-deadcode.txt | /home/dave/dcc-wt/tyd/build/prove/types2a-deadcode.log |
| verify | PASS | 66.2 | a74985b4 | VERIFY OK | /home/dave/dcc-wt/tyd/build/prove/types2a-verify.log |

`steps=9/9`
