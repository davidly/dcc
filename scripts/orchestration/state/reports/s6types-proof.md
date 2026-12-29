# Proof PASS: s6types (/home/dave/dcc-wt/s6 d10751b6)

head d10751b67318319ce593b5b3008f2c3a3e4daf03, parent /home/dave/dcc-wt/s6-parent, type fix, 2026-12-29 18:09:08

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | d10751b6 | clean, main is an ancestor, ./dcc is v4.0.0-386-gd10751b6 | /home/dave/dcc-wt/s6/build/prove/s6types-pre.log |
| gate | PASS | 96.1 | d10751b6 | d10751b6 full PASS clean 2026-12-29T17:59:08+11:00 | /home/dave/dcc-wt/s6/build/prove/s6types-gate.log |
| rg | PASS | 55.3 | d10751b6 | DIFF 168 (to classify): tests/diagnostics/sizeof-before-declaration.c g err; tests/diagnostics/sizeof-before-declaration.c g mac; tests/diagnostics/sizeof-before-declaration.c g rc | /home/dave/dcc-wt/s6/build/prove/s6types-rg.log |
| rg-e1 | PASS | 56.1 | d10751b6 | DIFF 188 (to classify): tests/diagnostics/sizeof-before-declaration.c g err; tests/diagnostics/sizeof-before-declaration.c g mac; tests/diagnostics/sizeof-before-declaration.c g rc | /home/dave/dcc-wt/s6/build/prove/s6types-rg-e1.log |
| rg-x | PASS | 35.8 | d10751b6 | DIFF 2 (to classify): /home/dave/dcc-plan/repro-s6/probes/o1.c gline mac; /home/dave/dcc-plan/repro-s6/probes/o2.c gline mac | /home/dave/dcc-wt/s6/build/prove/s6types-rg-x.log |
| fuzz | PASS | 346.0 | d10751b6 | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s6/build/prove/s6types-fuzz.log |
| perf | PASS | 0.0 | d10751b6 | 0 changed, 16 appended: "tprobenb" "tbug321" "tbug326" "tbug338" "tbug339" "tbug334" | /home/dave/dcc-wt/s6/build/prove/s6types-perf.log |
| deadcode | PASS | 58.1 | d10751b6 | 103 entries (limit 103), list /home/dave/dcc-wt/s6/build/prove/s6types-deadcode.txt | /home/dave/dcc-wt/s6/build/prove/s6types-deadcode.log |
| verify | PASS | 49.5 | d10751b6 | VERIFY OK | /home/dave/dcc-wt/s6/build/prove/s6types-verify.log |

`steps=9/9`
