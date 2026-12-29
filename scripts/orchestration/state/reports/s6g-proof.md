# Proof PASS: s6g (/home/dave/dcc-wt/s6-dead 565c9ef5)

head 565c9ef5a97f657fc2d70f5857fd2bddbb4d033c, parent /home/dave/dcc-wt/s6, type fix, 2026-12-29 21:30:58

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 565c9ef5 | clean, main is an ancestor, ./dcc is v4.0.0-407-g565c9ef5 | /home/dave/dcc-wt/s6-dead/build/prove/s6g-pre.log |
| gate | PASS | 129.1 | 565c9ef5 | 565c9ef5 full PASS clean 2026-12-29T21:20:28+11:00 | /home/dave/dcc-wt/s6-dead/build/prove/s6g-gate.log |
| rg | PASS | 65.9 | 565c9ef5 | RG PASS: 1139 files x 5 modes identical (local 100%, 65s) | /home/dave/dcc-wt/s6-dead/build/prove/s6g-rg.log |
| rg-e1 | PASS | 50.3 | 565c9ef5 | RG PASS: 1139 files x 5 modes identical (local 26% mint 35% bee 39%, 49s) | /home/dave/dcc-wt/s6-dead/build/prove/s6g-rg-e1.log |
| rg-x | PASS | 36.0 | 565c9ef5 | RG PASS: 362 files x 5 modes identical (local 27% mint 33% bee 40%, 35s) | /home/dave/dcc-wt/s6-dead/build/prove/s6g-rg-x.log |
| fuzz | PASS | 333.2 | 565c9ef5 | BLK1:ok181,limit-only19 BLK2:ok188,limit-only12 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/s6-dead/build/prove/s6g-fuzz.log |
| perf | PASS | 0.0 | 565c9ef5 | 64 row(s) lowered: attnc11 calc calcopt fint forint pint tbitscor tblkdefr tblkdtag tblkpar tbytdag tbytepre tc89comp tc89swjt tc99scpe tcaslv tchess tclitini tcmpfrm tenumshd tforinit tframval tfuzzblk tfuzzcl2 tfuzzcl3 tfuzzcl6 tfuzzcl7 tfuzzclo tfuzzscp tinline tiyreg tlongexp tmacwide tmirconv tmirhome tnulstr too torascop tparrgrp tpffmt tptrcasg tptrcnd tptrwoff tretnar tslothol tstfptr tstr2d tswblk ttagmem ttdgrid tvastruc tvla tuseb4dl tfortyp tdeclvis tanonblk tframeal tnestfp ttagbind tblkhome tblkfn tbug290 tszvlan tbug347, 5 appended: tcomrow tfltcom tptrdif2 tptrlstp tsizupd | /home/dave/dcc-wt/s6-dead/build/prove/s6g-perf.log |
| deadcode | PASS | 69.3 | 565c9ef5 | 2 entries (limit 2), list /home/dave/dcc-wt/s6-dead/build/prove/s6g-deadcode.txt | /home/dave/dcc-wt/s6-dead/build/prove/s6g-deadcode.log |
| verify | PASS | 75.2 | 565c9ef5 | VERIFY OK | /home/dave/dcc-wt/s6-dead/build/prove/s6g-verify.log |

`steps=9/9`
