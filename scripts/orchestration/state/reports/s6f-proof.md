# Proof PASS: s6f (/home/dave/dcc-wt/s6 9ab56624)

head 9ab5662433baef9fdd39dc36092a08149fe16cef, parent /home/dave/dcc-wt/s6-parent, type fix, 2026-12-29 21:11:30

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 15.8 | 9ab56624 | clean, main is an ancestor, rebuilt ./dcc (v4.0.0-406-g9ab56624) | /home/dave/dcc-wt/s6/build/prove/s6f-pre.log |
| gate | PASS | 115.9 | 9ab56624 | 9ab56624 full PASS clean 2026-12-29T21:00:13+11:00 | /home/dave/dcc-wt/s6/build/prove/s6f-gate.log |
| rg | PASS | 77.0 | 9ab56624 | DIFF 489 (to classify): tests/adaint.c g mac; tests/attnc11.c g mac; tests/attnc11.c gline mac | /home/dave/dcc-wt/s6/build/prove/s6f-rg.log |
| rg-e1 | PASS | 63.8 | 9ab56624 | DIFF 489 (to classify): tests/adaint.c g mac; tests/attnc11.c g mac; tests/attnc11.c gline mac | /home/dave/dcc-wt/s6/build/prove/s6f-rg-e1.log |
| rg-x | PASS | 36.4 | 9ab56624 | DIFF 33 (to classify): /home/dave/dcc-plan/repro-s6/probes/c4.c g mac; /home/dave/dcc-plan/repro-s6/probes/cb1.c g mac; /home/dave/dcc-plan/repro-s6/probes/cb3.c g mac | /home/dave/dcc-wt/s6/build/prove/s6f-rg-x.log |
| fuzz | PASS | 344.8 | 9ab56624 | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s6/build/prove/s6f-fuzz.log |
| perf | PASS | 0.0 | 9ab56624 | 64 row(s) lowered: attnc11 calc calcopt fint forint pint tbitscor tblkdefr tblkdtag tblkpar tbytdag tbytepre tc89comp tc89swjt tc99scpe tcaslv tchess tclitini tcmpfrm tenumshd tforinit tframval tfuzzblk tfuzzcl2 tfuzzcl3 tfuzzcl6 tfuzzcl7 tfuzzclo tfuzzscp tinline tiyreg tlongexp tmacwide tmirconv tmirhome tnulstr too torascop tparrgrp tpffmt tptrcasg tptrcnd tptrwoff tretnar tslothol tstfptr tstr2d tswblk ttagmem ttdgrid tvastruc tvla tuseb4dl tfortyp tdeclvis tanonblk tframeal tnestfp ttagbind tblkhome tblkfn tbug290 tszvlan tbug347, 5 appended: tcomrow tfltcom tptrdif2 tptrlstp tsizupd | /home/dave/dcc-wt/s6/build/prove/s6f-perf.log |
| deadcode | PASS | 77.3 | 9ab56624 | 103 entries (limit 103), list /home/dave/dcc-wt/s6/build/prove/s6f-deadcode.txt | /home/dave/dcc-wt/s6/build/prove/s6f-deadcode.log |
| verify | PASS | 77.7 | 9ab56624 | VERIFY OK | /home/dave/dcc-wt/s6/build/prove/s6f-verify.log |

`steps=9/9`
