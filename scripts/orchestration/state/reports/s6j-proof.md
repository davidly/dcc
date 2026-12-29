# Proof PASS: s6j (/home/dave/dcc-wt/s6-m2 7bab40fa)

head 7bab40fa7a3f366d2e3fd4088537ee2f2bec4e16, parent /home/dave/dcc-wt/s6-dead, type fix, 2026-12-29 22:14:29

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 7bab40fa | clean, main is an ancestor, ./dcc is v4.0.0-420-g7bab40fa | /home/dave/dcc-wt/s6-m2/build/prove/s6j-pre.log |
| gate | PASS | 102.9 | 7bab40fa | 7bab40fa full PASS clean 2026-12-29T22:01:59+11:00 dgbee | /home/dave/dcc-wt/s6-m2/build/prove/s6j-gate.log |
| rg | PASS | 51.1 | 7bab40fa | DIFF 161 (to classify): tests/cint.c gline mac; tests/cint.c nonarrow mac; tests/cint.c plain mac | /home/dave/dcc-wt/s6-m2/build/prove/s6j-rg.log |
| rg-e1 | PASS | 71.7 | 7bab40fa | DIFF 161 (to classify): tests/cint.c gline mac; tests/cint.c nonarrow mac; tests/cint.c plain mac | /home/dave/dcc-wt/s6-m2/build/prove/s6j-rg-e1.log |
| rg-x | PASS | 41.9 | 7bab40fa | DIFF 8 (to classify): /home/dave/dcc-plan/repro-s6/probes/o4.c gline mac; /home/dave/dcc-plan/repro-s6/probes/o4.c nonarrow mac; /home/dave/dcc-plan/repro-s6/probes/o4.c plain mac | /home/dave/dcc-wt/s6-m2/build/prove/s6j-rg-x.log |
| fuzz | PASS | 482.9 | 7bab40fa | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s6-m2/build/prove/s6j-fuzz.log |
| perf | PASS | 0.0 | 7bab40fa | 28 row(s) lowered: cint tallocx tcastcnd tcrcfix tctxflt tdblnot tenumsh1 tenumshd tenumshf tforhex tforinc tforsco tforseq tfreid tindopt tindres tinlcap3 tinline tmirfix tphiarm tphihome treg tugcore ts3p1 trowcond tspanbd tbug290 tbug346, 4 appended: tbitflt tfptab tinlret tshrnul | /home/dave/dcc-wt/s6-m2/build/prove/s6j-perf.log |
| deadcode | PASS | 51.0 | 7bab40fa | 2 entries (limit 2), list /home/dave/dcc-wt/s6-m2/build/prove/s6j-deadcode.txt | /home/dave/dcc-wt/s6-m2/build/prove/s6j-deadcode.log |
| verify | PASS | 50.8 | 7bab40fa | VERIFY OK | /home/dave/dcc-wt/s6-m2/build/prove/s6j-verify.log |

`steps=9/9`
