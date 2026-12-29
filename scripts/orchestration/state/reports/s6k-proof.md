# Proof PASS: s6k (/home/dave/dcc-wt/s6-m2 633b92a2)

head 633b92a2cb0e53898a500a19d391fe81e095714c, parent /home/dave/dcc-wt/s6-parent, type fix, 2026-12-29 22:35:18

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 15.0 | 633b92a2 | clean, main is an ancestor, rebuilt ./dcc (v4.0.0-425-g633b92a2) | /home/dave/dcc-wt/s6-m2/build/prove/s6k-pre.log |
| gate | PASS | 102.7 | 633b92a2 | 633b92a2 full PASS clean 2026-12-29T22:25:50+11:00 dgbee | /home/dave/dcc-wt/s6-m2/build/prove/s6k-gate.log |
| rg | PASS | 52.2 | 633b92a2 | DIFF 188 (to classify): tests/cint.c gline mac; tests/cint.c nonarrow mac; tests/cint.c plain mac | /home/dave/dcc-wt/s6-m2/build/prove/s6k-rg.log |
| rg-e1 | PASS | 48.6 | 633b92a2 | DIFF 188 (to classify): tests/cint.c gline mac; tests/cint.c nonarrow mac; tests/cint.c plain mac | /home/dave/dcc-wt/s6-m2/build/prove/s6k-rg-e1.log |
| rg-x | PASS | 36.0 | 633b92a2 | DIFF 8 (to classify): /home/dave/dcc-plan/repro-s6/probes/o4.c gline mac; /home/dave/dcc-plan/repro-s6/probes/o4.c nonarrow mac; /home/dave/dcc-plan/repro-s6/probes/o4.c plain mac | /home/dave/dcc-wt/s6-m2/build/prove/s6k-rg-x.log |
| fuzz | PASS | 325.3 | 633b92a2 | BLK1:ok180,INVALID1,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s6-m2/build/prove/s6k-fuzz.log |
| perf | PASS | 0.0 | 633b92a2 | 28 row(s) lowered: cint tallocx tcastcnd tcrcfix tctxflt tdblnot tenumsh1 tenumshd tenumshf tforhex tforinc tforsco tforseq tfreid tindopt tindres tinlcap3 tinline tmirfix tphiarm tphihome treg tugcore ts3p1 trowcond tspanbd tbug290 tbug346, 6 appended: tbitflt tboolptr tfptab tinlret tnormobj tshrnul | /home/dave/dcc-wt/s6-m2/build/prove/s6k-perf.log |
| deadcode | PASS | 52.4 | 633b92a2 | 2 entries (limit 2), list /home/dave/dcc-wt/s6-m2/build/prove/s6k-deadcode.txt | /home/dave/dcc-wt/s6-m2/build/prove/s6k-deadcode.log |
| verify | PASS | 53.2 | 633b92a2 | VERIFY OK | /home/dave/dcc-wt/s6-m2/build/prove/s6k-verify.log |

`steps=9/9`
