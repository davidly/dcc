# Proof PASS: s6e (/home/dave/dcc-wt/s6 698078a8)

head 698078a8a4e24737b2f32a9daa6d1427e55d7943, parent /home/dave/dcc-wt/s6-parent, type fix, 2026-12-29 20:44:01

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 18.5 | 698078a8 | clean, main is an ancestor, rebuilt ./dcc (v4.0.0-405-g698078a8) | /home/dave/dcc-wt/s6/build/prove/s6e-pre.log |
| gate | PASS | 108.1 | 698078a8 | 698078a8 full PASS clean 2026-12-29T20:33:15+11:00 | /home/dave/dcc-wt/s6/build/prove/s6e-gate.log |
| rg | PASS | 53.9 | 698078a8 | DIFF 489 (to classify): tests/adaint.c g mac; tests/attnc11.c g mac; tests/attnc11.c gline mac | /home/dave/dcc-wt/s6/build/prove/s6e-rg.log |
| rg-e1 | PASS | 79.9 | 698078a8 | DIFF 490 (to classify): tests/adaint.c g mac; tests/attnc11.c g mac; tests/attnc11.c gline mac | /home/dave/dcc-wt/s6/build/prove/s6e-rg-e1.log |
| rg-x | PASS | 36.2 | 698078a8 | DIFF 33 (to classify): /home/dave/dcc-plan/repro-s6/probes/c4.c g mac; /home/dave/dcc-plan/repro-s6/probes/cb1.c g mac; /home/dave/dcc-plan/repro-s6/probes/cb3.c g mac | /home/dave/dcc-wt/s6/build/prove/s6e-rg-x.log |
| fuzz | PASS | 337.2 | 698078a8 | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s6/build/prove/s6e-fuzz.log |
| perf | PASS | 0.0 | 698078a8 | 64 row(s) lowered: attnc11 calc calcopt fint forint pint tbitscor tblkdefr tblkdtag tblkpar tbytdag tbytepre tc89comp tc89swjt tc99scpe tcaslv tchess tclitini tcmpfrm tenumshd tforinit tframval tfuzzblk tfuzzcl2 tfuzzcl3 tfuzzcl6 tfuzzcl7 tfuzzclo tfuzzscp tinline tiyreg tlongexp tmacwide tmirconv tmirhome tnulstr too torascop tparrgrp tpffmt tptrcasg tptrcnd tptrwoff tretnar tslothol tstfptr tstr2d tswblk ttagmem ttdgrid tvastruc tvla tuseb4dl tfortyp tdeclvis tanonblk tframeal tnestfp ttagbind tblkhome tblkfn tbug290 tszvlan tbug347, 5 appended: tcomrow tfltcom tptrdif2 tptrlstp tsizupd | /home/dave/dcc-wt/s6/build/prove/s6e-perf.log |
| deadcode | PASS | 65.5 | 698078a8 | 103 entries (limit 103), list /home/dave/dcc-wt/s6/build/prove/s6e-deadcode.txt | /home/dave/dcc-wt/s6/build/prove/s6e-deadcode.log |
| verify | PASS | 74.0 | 698078a8 | VERIFY OK | /home/dave/dcc-wt/s6/build/prove/s6e-verify.log |

`steps=9/9`
