# Proof PASS: s5c (/home/dave/dcc-wt/s5c 4176dca0)

head 4176dca07a29c91b08cdde4469b9a2cf27aa0213, parent /home/dave/dcc-wt/s5c-parent, type fix, 2026-12-29 07:29:44

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 4176dca0 | clean, main is an ancestor, ./dcc is v4.0.0-341-g4176dca0 | /home/dave/dcc-wt/s5c/build/prove/s5c-pre.log |
| gate | PASS | 78.8 | 4176dca0 | 4176dca0 full PASS clean 2026-12-29T07:21:40+11:00 | /home/dave/dcc-wt/s5c/build/prove/s5c-gate.log |
| rg | PASS | 48.1 | 4176dca0 | DIFF 70 (to classify): tests/tanonsz.c g err; tests/tanonsz.c g mac; tests/tanonsz.c g rc | /home/dave/dcc-wt/s5c/build/prove/s5c-rg.log |
| fuzz | PASS | 336.2 | 4176dca0 | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s5c/build/prove/s5c-fuzz.log |
| perf | PASS | 0.0 | 4176dca0 | 0 changed, 7 appended: "tlongnam" "tanonsz" "tbug201" "tbug289" "tbug290" "tbug291" | /home/dave/dcc-wt/s5c/build/prove/s5c-perf.log |
| deadcode | PASS | 49.6 | 4176dca0 | 102 entries (limit 103), list /home/dave/dcc-wt/s5c/build/prove/s5c-deadcode.txt | /home/dave/dcc-wt/s5c/build/prove/s5c-deadcode.log |
| verify | PASS | 50.0 | 4176dca0 | VERIFY OK | /home/dave/dcc-wt/s5c/build/prove/s5c-verify.log |

`steps=7/7`
