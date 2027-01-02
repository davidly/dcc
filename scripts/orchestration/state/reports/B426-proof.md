# Proof PASS: B426 (/home/dave/dcc-wt/b426 7c880a43)

head 7c880a43bf247df35723b4a7173205fd9571ad1f, parent /home/dave/dcc-wt/par, type fix, 2027-01-02 12:28:12

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 7c880a43 | clean, main is an ancestor, ./dcc is v4.0.0-536-g7c880a43 | /home/dave/dcc-wt/b426/build/prove/B426-pre.log |
| gate | PASS | 124.3 | 7c880a43 | 7c880a43 full PASS clean 2027-01-02T12:14:46+11:00 mint | /home/dave/dcc-wt/b426/build/prove/B426-gate.log |
| rg | PASS | 51.2 | 7c880a43 | DIFF 4 (to classify): tests/wumpus.c gline mac; tests/wumpus.c nonarrow mac; tests/wumpus.c plain mac | /home/dave/dcc-wt/b426/build/prove/B426-rg.log |
| rg-e1 | PASS | 86.4 | 7c880a43 | DIFF 4 (to classify): tests/wumpus.c gline mac; tests/wumpus.c nonarrow mac; tests/wumpus.c plain mac | /home/dave/dcc-wt/b426/build/prove/B426-rg-e1.log |
| rg-x | PASS | 66.4 | 7c880a43 | RG PASS: 362 files x 5 modes identical (local 36% mint 33% bee 31%, 66s) | /home/dave/dcc-wt/b426/build/prove/B426-rg-x.log |
| fuzz | PASS | 497.2 | 7c880a43 | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/b426/build/prove/B426-fuzz.log |
| perf | PASS | 0.0 | 7c880a43 | 36 row(s) lowered: adaint bint fint forint targlim tblkncmp tblkptr tbool tbytepre tctypw tdvbyte tfchunk tfedge tfgscan tfmode tfreid tfuzzcl7 tguardct tinline tlongopt tmallrnd tmirfast tpeepop tpfargs tpostptr tregnarw tshrnul tszblock ttmpcl wumpus tptarow tuseb4dl tptrlof trowcond tbug346 tnaralia, 2 appended: tcnstjmp tjmpout | /home/dave/dcc-wt/b426/build/prove/B426-perf.log |
| deadcode | PASS | 52.4 | 7c880a43 | 2 entries (limit 2), list /home/dave/dcc-wt/b426/build/prove/B426-deadcode.txt | /home/dave/dcc-wt/b426/build/prove/B426-deadcode.log |
| verify | PASS | 52.3 | 7c880a43 | VERIFY OK | /home/dave/dcc-wt/b426/build/prove/B426-verify.log |

`steps=9/9`
