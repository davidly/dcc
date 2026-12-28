# Proof PASS: s4f (/home/dave/dcc-wt/s4f 4aed77d6)

head 4aed77d6f7dd8af92a6d20dcd17e212e55d019c9, parent /home/dave/dcc-wt/s4f-parent, type fix, 2026-12-28 17:17:01

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 4aed77d6 | clean, main is an ancestor, ./dcc is v4.0.0-269-g4aed77d6 | /home/dave/dcc-wt/s4f/build/prove/s4f-pre.log |
| gate | PASS | 67.2 | 4aed77d6 | 4aed77d6 full PASS clean 2026-12-28T17:08:01+11:00 | /home/dave/dcc-wt/s4f/build/prove/s4f-gate.log |
| rg | PASS | 46.5 | 4aed77d6 | DIFF 941 (to classify): tests/a1.c gline mac; tests/a1.c nonarrow mac; tests/a1.c plain mac | /home/dave/dcc-wt/s4f/build/prove/s4f-rg.log |
| rg-e1 | PASS | 47.7 | 4aed77d6 | DIFF 941 (to classify): tests/a1.c gline mac; tests/a1.c nonarrow mac; tests/a1.c plain mac | /home/dave/dcc-wt/s4f/build/prove/s4f-rg-e1.log |
| fuzz | PASS | 346.1 | 4aed77d6 | BLK1:ok164,INVALID1,limit-only35 BLK2:ok174,limit-only26 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s4f/build/prove/s4f-fuzz.log |
| perf | PASS | 0.0 | 4aed77d6 | 0 changed, 10 appended: "tbytestp" "tcmp32k" "tfortyp" "ttdhide" "tbug196" "tbug205" | /home/dave/dcc-wt/s4f/build/prove/s4f-perf.log |
| deadcode | PASS | 49.2 | 4aed77d6 | 102 entries (limit 103), list /home/dave/dcc-wt/s4f/build/prove/s4f-deadcode.txt | /home/dave/dcc-wt/s4f/build/prove/s4f-deadcode.log |
| verify | PASS | 50.3 | 4aed77d6 | VERIFY OK | /home/dave/dcc-wt/s4f/build/prove/s4f-verify.log |

`steps=8/8`
