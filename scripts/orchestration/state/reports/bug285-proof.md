# Proof PASS: bug285 (/home/dave/dcc-wt/bug285 c50d7db6)

head c50d7db65ab4b2157ff9d175ec81464588cb3b92, parent /home/dave/dcc-wt/s5c-parent, type fix, 2026-12-29 05:36:12

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 14.6 | c50d7db6 | clean, main is an ancestor, rebuilt ./dcc (v4.0.0-330-gc50d7db6) | /home/dave/dcc-wt/bug285/build/prove/bug285-pre.log |
| gate | PASS | 77.5 | c50d7db6 | c50d7db6 full PASS clean 2026-12-29T05:26:57+11:00 | /home/dave/dcc-wt/bug285/build/prove/bug285-gate.log |
| rg | PASS | 48.2 | c50d7db6 | DIFF 11 (to classify): tests/tbug285.c gline mac; tests/tbug285.c nonarrow mac; tests/tbug285.c plain mac | /home/dave/dcc-wt/bug285/build/prove/bug285-rg.log |
| fuzz | PASS | 350.4 | c50d7db6 | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/bug285/build/prove/bug285-fuzz.log |
| perf | PASS | 0.0 | c50d7db6 | 0 changed, 2 appended: "tbug285" "tbug287" | /home/dave/dcc-wt/bug285/build/prove/bug285-perf.log |
| deadcode | PASS | 78.5 | c50d7db6 | 102 entries (limit 103), list /home/dave/dcc-wt/bug285/build/prove/bug285-deadcode.txt | /home/dave/dcc-wt/bug285/build/prove/bug285-deadcode.log |
| verify | PASS | 78.1 | c50d7db6 | VERIFY OK | /home/dave/dcc-wt/bug285/build/prove/bug285-verify.log |

`steps=7/7`
