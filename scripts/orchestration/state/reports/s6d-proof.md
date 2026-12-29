# Proof PASS: s6d (/home/dave/dcc-wt/s6 2b29d127)

head 2b29d127fe45da691cf2dbf98b7bb40892272d5b, parent /home/dave/dcc-wt/s6-parent, type fix, 2026-12-29 19:58:56

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 2b29d127 | clean, main is an ancestor, ./dcc is v4.0.0-403-g2b29d127 | /home/dave/dcc-wt/s6/build/prove/s6d-pre.log |
| gate | PASS | 120.6 | 2b29d127 | 2b29d127 full PASS clean 2026-12-29T19:46:08+11:00 | /home/dave/dcc-wt/s6/build/prove/s6d-gate.log |
| rg | PASS | 77.4 | 2b29d127 | DIFF 489 (to classify): tests/adaint.c g mac; tests/attnc11.c g mac; tests/attnc11.c gline mac | /home/dave/dcc-wt/s6/build/prove/s6d-rg.log |
| rg-e1 | PASS | 50.7 | 2b29d127 | DIFF 489 (to classify): tests/adaint.c g mac; tests/attnc11.c g mac; tests/attnc11.c gline mac | /home/dave/dcc-wt/s6/build/prove/s6d-rg-e1.log |
| rg-x | PASS | 36.5 | 2b29d127 | DIFF 33 (to classify): /home/dave/dcc-plan/repro-s6/probes/c4.c g mac; /home/dave/dcc-plan/repro-s6/probes/cb1.c g mac; /home/dave/dcc-plan/repro-s6/probes/cb3.c g mac | /home/dave/dcc-wt/s6/build/prove/s6d-rg-x.log |
| fuzz | PASS | 375.6 | 2b29d127 | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s6/build/prove/s6d-fuzz.log |
| perf | PASS | 0.0 | 2b29d127 | 64 row(s) lowered: attnc11 calc calcopt fint forint pint tbitscor tblkdefr tblkdtag tblkpar tbytdag tbytepre tc89comp tc89swjt tc99scpe tcaslv tchess tclitini tcmpfrm tenumshd tforinit tframval tfuzzblk tfuzzcl2 tfuzzcl3 tfuzzcl6 tfuzzcl7 tfuzzclo tfuzzscp tinline tiyreg tlongexp tmacwide tmirconv tmirhome tnulstr too torascop tparrgrp tpffmt tptrcasg tptrcnd tptrwoff tretnar tslothol tstfptr tstr2d tswblk ttagmem ttdgrid tvastruc tvla tuseb4dl tfortyp tdeclvis tanonblk tframeal tnestfp ttagbind tblkhome tblkfn tbug290 tszvlan tbug347, 5 appended: tcomrow tfltcom tptrdif2 tptrlstp tsizupd | /home/dave/dcc-wt/s6/build/prove/s6d-perf.log |
| deadcode | PASS | 166.2 | 2b29d127 | 103 entries (limit 103), list /home/dave/dcc-wt/s6/build/prove/s6d-deadcode.txt | /home/dave/dcc-wt/s6/build/prove/s6d-deadcode.log |
| verify | PASS | 62.2 | 2b29d127 | VERIFY OK | /home/dave/dcc-wt/s6/build/prove/s6d-verify.log |

`steps=9/9`
