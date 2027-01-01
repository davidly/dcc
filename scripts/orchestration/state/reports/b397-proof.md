# Proof PASS: b397 (/home/dave/dcc-wt/b397 2dd98ff8)

head 2dd98ff8c27aef18d006779f9a1f7549f7dd99bd, parent /home/dave/dcc-wt/b397p, type fix, 2027-01-02 04:56:33

| step | result | secs | sha | evidence | log |
|---|---|---|---|---|---|
| pre | PASS | 0.0 | 2dd98ff8 | clean, main is an ancestor, ./dcc is v4.0.0-507-g2dd98ff8 | /home/dave/dcc-wt/b397/build/prove/b397-pre.log |
| gate | PASS | 106.4 | 2dd98ff8 | 2dd98ff8 full PASS clean 2027-01-02T04:47:03+11:00 dgbee | /home/dave/dcc-wt/b397/build/prove/b397-gate.log |
| rg | PASS | 50.7 | 2dd98ff8 | DIFF 713 (to classify): tests/adaint.c g mac; tests/adaint.c gline mac; tests/adaint.c nonarrow mac | /home/dave/dcc-wt/b397/build/prove/b397-rg.log |
| rg-e1 | PASS | 49.8 | 2dd98ff8 | DIFF 713 (to classify): tests/adaint.c g mac; tests/adaint.c gline mac; tests/adaint.c nonarrow mac | /home/dave/dcc-wt/b397/build/prove/b397-rg-e1.log |
| rg-x | PASS | 36.9 | 2dd98ff8 | DIFF 47 (to classify): /home/dave/dcc-plan/repro-s6/probes/bug298.c gline mac; /home/dave/dcc-plan/repro-s6/probes/bug298.c nonarrow mac; /home/dave/dcc-plan/repro-s6/probes/bug298.c plain mac | /home/dave/dcc-wt/b397/build/prove/b397-rg-x.log |
| fuzz | PASS | 315.7 | 2dd98ff8 | BLK1:ok182,limit-only18 BLK2:ok189,limit-only11 FLT:ok118,INVALID2 FRONT:ok34 | /home/dave/dcc-wt/b397/build/prove/b397-fuzz.log |
| perf | PASS | 0.0 | 2dd98ff8 | 17 row(s) lowered: forint tbitflt tbsearch tfuzzcl4 tinlcap1 too tptrlstp tshlcnt tvla ttdhide trowcond tnaralia tstru255 trowmem trowdeep tfpdeep tptrasg, 17 appended: tvlaptr tcallpar tinlsret tvlarow tvlaadr tasgcst tdifsel tfptyp tincsel tinladr tinlvrow tvlatyd tvlastep tinlconv tinlres trowlen trowin | /home/dave/dcc-wt/b397/build/prove/b397-perf.log |
| deadcode | PASS | 56.7 | 2dd98ff8 | 2 entries (limit 2), list /home/dave/dcc-wt/b397/build/prove/b397-deadcode.txt | /home/dave/dcc-wt/b397/build/prove/b397-deadcode.log |
| verify | PASS | 59.5 | 2dd98ff8 | VERIFY OK | /home/dave/dcc-wt/b397/build/prove/b397-verify.log |

`steps=9/9`
