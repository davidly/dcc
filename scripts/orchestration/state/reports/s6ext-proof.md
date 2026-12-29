# Proof PASS: s6ext (/home/dave/dcc-wt/s6 6ee1fc3a)

head 6ee1fc3a0e83466037704eabc454d86e18524b9f, parent /home/dave/dcc-wt/s6-parent, type fix, 2026-12-29 10:52:28

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 6ee1fc3a | clean, main is an ancestor, ./dcc is v4.0.0-361-g6ee1fc3a | /home/dave/dcc-wt/s6/build/prove/s6ext-pre.log |
| gate | PASS | 107.0 | 6ee1fc3a | 6ee1fc3a full PASS clean 2026-12-29T10:43:12+11:00 | /home/dave/dcc-wt/s6/build/prove/s6ext-gate.log |
| rg | PASS | 47.6 | 6ee1fc3a | DIFF 218 (to classify): tests/diagnostics/sizeof-constant-expression-missing-lparen.c g err; tests/diagnostics/sizeof-constant-expression-missing-lparen.c gline err; tests/diagnostics/sizeof-constant-expression-missing-lparen.c nonarrow err | /home/dave/dcc-wt/s6/build/prove/s6ext-rg.log |
| rg-e1 | PASS | 48.1 | 6ee1fc3a | DIFF 218 (to classify): tests/diagnostics/sizeof-constant-expression-missing-lparen.c g err; tests/diagnostics/sizeof-constant-expression-missing-lparen.c gline err; tests/diagnostics/sizeof-constant-expression-missing-lparen.c nonarrow err | /home/dave/dcc-wt/s6/build/prove/s6ext-rg-e1.log |
| rg-x | PASS | 33.8 | 6ee1fc3a | DIFF 1542 (to classify): /home/dave/dcc-wt/scratch-s6/xs6/a02.c g mac; /home/dave/dcc-wt/scratch-s6/xs6/a02.c gline mac; /home/dave/dcc-wt/scratch-s6/xs6/a02.c nonarrow mac | /home/dave/dcc-wt/s6/build/prove/s6ext-rg-x.log |
| fuzz | PASS | 311.2 | 6ee1fc3a | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s6/build/prove/s6ext-fuzz.log |
| perf | PASS | 0.0 | 6ee1fc3a | 0 changed, 14 appended: "tbug164" "tbug301" "tstrrow" "tstunsz" "tbug295" "tbug304" | /home/dave/dcc-wt/s6/build/prove/s6ext-perf.log |
| deadcode | PASS | 57.2 | 6ee1fc3a | 102 entries (limit 103), list /home/dave/dcc-wt/s6/build/prove/s6ext-deadcode.txt | /home/dave/dcc-wt/s6/build/prove/s6ext-deadcode.log |
| verify | PASS | 57.4 | 6ee1fc3a | VERIFY OK | /home/dave/dcc-wt/s6/build/prove/s6ext-verify.log |

`steps=9/9`
