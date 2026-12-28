# Proof PASS: s4g (/home/dave/dcc-wt/s4g bf1cf721)

head bf1cf721a4591468501dbb79ce42600cd7f9ebca, parent /home/dave/dcc-wt/s4g-parent, type fix, 2026-12-28 21:01:28

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | bf1cf721 | clean, 2b50b695 is an ancestor, ./dcc is v4.0.0-283-gbf1cf721 | /home/dave/dcc-wt/s4g/build/prove/s4g-pre.log |
| gate | PASS | 69.9 | bf1cf721 | bf1cf721 full PASS clean 2026-12-28T20:52:47+11:00 | /home/dave/dcc-wt/s4g/build/prove/s4g-gate.log |
| rg | PASS | 40.8 | bf1cf721 | DIFF 4380 (to classify): tests/00040b.c g mac; tests/00040b.c gline mac; tests/00040b.c nonarrow mac | /home/dave/dcc-wt/s4g/build/prove/s4g-rg.log |
| rg-e1 | PASS | 48.5 | bf1cf721 | DIFF 4380 (to classify): tests/00040b.c g mac; tests/00040b.c gline mac; tests/00040b.c nonarrow mac | /home/dave/dcc-wt/s4g/build/prove/s4g-rg-e1.log |
| fuzz | PASS | 332.4 | bf1cf721 | BLK1:ok171,INVALID1,limit-only28 BLK2:ok183,limit-only17 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s4g/build/prove/s4g-fuzz.log |
| perf | PASS | 0.0 | bf1cf721 | 0 changed, 11 appended: "tdeclvis" "tmembnam" "tbug194" "tanonblk" "tprmtyp" "tcommapt" | /home/dave/dcc-wt/s4g/build/prove/s4g-perf.log |
| deadcode | PASS | 49.5 | bf1cf721 | 102 entries (limit 103), list /home/dave/dcc-wt/s4g/build/prove/s4g-deadcode.txt | /home/dave/dcc-wt/s4g/build/prove/s4g-deadcode.log |
| verify | PASS | 49.9 | bf1cf721 | VERIFY OK | /home/dave/dcc-wt/s4g/build/prove/s4g-verify.log |

`steps=8/8`
