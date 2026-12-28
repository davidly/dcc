# Proof PASS: s5a (/home/dave/dcc-wt/s5a e5c3f233)

head e5c3f2330fc724b34b501a292b60bef770d502ae, parent /home/dave/dcc-wt/s5a-base, type fix, 2026-12-29 02:41:03

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 15.8 | e5c3f233 | clean, main is an ancestor, rebuilt ./dcc (v4.0.0-327-ge5c3f233) | /home/dave/dcc-wt/s5a/build/prove/s5a-pre.log |
| gate | PASS | 77.8 | e5c3f233 | e5c3f233 full PASS clean 2026-12-29T02:34:18+11:00 | /home/dave/dcc-wt/s5a/build/prove/s5a-gate.log |
| rg | PASS | 49.7 | e5c3f233 | DIFF 1957 (to classify): tests/00040b.c g mac; tests/00040b.c gline mac; tests/00040b.c nonarrow mac | /home/dave/dcc-wt/s5a/build/prove/s5a-rg.log |
| rg-e1 | PASS | 48.7 | e5c3f233 | DIFF 1957 (to classify): tests/00040b.c g mac; tests/00040b.c gline mac; tests/00040b.c nonarrow mac | /home/dave/dcc-wt/s5a/build/prove/s5a-rg-e1.log |
| fuzz | PASS | 306.7 | e5c3f233 | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s5a/build/prove/s5a-fuzz.log |
| perf | PASS | 0.0 | e5c3f233 | 0 changed, 14 appended: "tbytcmp" "tvaloop" "ttagbind" "trowcond" "tblkhome" "tbug195" | /home/dave/dcc-wt/s5a/build/prove/s5a-perf.log |
| verify | PASS | 0.1 | e5c3f233 | VERIFY OK | /home/dave/dcc-wt/s5a/build/prove/s5a-verify.log |

`steps=7/7`
