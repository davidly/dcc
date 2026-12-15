# S3p7d Phase 0 handoff (updated as milestones land)

Base 7a0060e3. Worktrees (detached): s3p7d-base (parent, built), s3p7d (parent + P2 prototype, built), s3p7d-flip (flip + P1g + same P2 source (kinds 4/16 present, default kinds=3), built).
Scratch: ~/dcc-plan/probe/S3p7d/ : dump.sh, cyc.sh, cv.py, genshape.py, apps.txt, dumps/{base,flip,flip2,flipk7,flipk23}, gen/ gen2/ (shape corpus), p2.patch (= s3p7d diff vs base), logs.

## Done
* Q1 mechanism: typed lowering emits explicit MIR_UNARY (mir_lower_conversion dcc_mir.c:2555; storeind assign :5459-5464; shift count mir_lower_shift_count :3390); deferred block locals are untyped at lowering (no conversion) and M8.conversion skips store conversions via mir_spilled_argument_source_type_valid (dcc_mir.c:14191, dcc_mir_spilled_cfg.c:34136). Function scope on the PARENT pays it (pf1 direct/viacopy/viacast).
* cv.py: the S3p7b "conv" class (13 apps) = net extra conversions flip-vs-base: arith operand 33, compare operand 17, shift count 17, store 9, return 7, arg 3. P2 (store+shift) covers 26/86 (~30%).
* P2 prototype = normalization pass 11 (costed alternative, mir_end_function loop bound 12), kinds bitmask DCC_S7D (1 store, 2 shift, 4 byte->word binary operand, 8 allow phi-derived, 16 return).
  Exclusion added: phi-derived source (tlogblk nopeep +33 cycles: spilled-phi-slot candidate costed better statically, +12..21 cycles/fn dynamically).
* Parent gate (kinds 3 + phi exclusion): `GATE full PASS`, 0 regressing rows (gate-p2b.log). First attempt without exclusion: tlogblk nopeep +33 (gate-p2.log).
* Parent RG (13687 files x 6 modes, rg-p2.log): 497 files differ in .mac (plain, gline, stk, c, nonarrow), -g identical, rc/stdout/stderr identical; net -8636 lines; larger 2 (+1 line), smaller 495; changed tests: tblktern tblkword tlongcnv tshlcnt tslothol tvacur1 tvacur3.
* Improved rows (scratch capture, runall-7.log, perf-scratch.csv): 7 apps, all cells <=, none worse (tshlcnt -0.8% cyc, -384 B...).
* Oracle gen (60 files x 3 modes): 180 OK. Oracle gen2+mut running -> oracle-mut.log.
* S3p7a 7 collateral apps: fold fires 1-7x each but alternative never selected (costed) => identical; tsjdeep `deep`: nonlocal-descent kernel lost by the fold (that was the x3).

## Pending
DONE (all measurements complete; report written to ~/dcc-plan/reports/S3p7d.md). Remaining: nothing for Phase 0. sansplit: 8 findings at the pre-existing site (gaps/S3p7cx356.c); timesplit PASS total 1.022; flip gates: 126 rows (k3), 124 rows but +3 apps (k23).
Rule slip to report: dcc_mir.c pass rewritten once with a python file writer (should have used edit).
