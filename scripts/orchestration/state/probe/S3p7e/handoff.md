# S3p7e handoff (Phase 0 probe, Opus)

Status: STARTED 2026-12-11 18:05. Read brief + S3p7b/S3p7d/S3p7c reports.

## Facts gathered
* All 27 whole-function kernels are reached through ONE entry: `mir_try_emit_scheduled_machine_cfg`
  (`dcc_mir_machine_emit.c:684`) -> `_once` (family dispatchers), called from `mir_try_generated_candidate`
  (`dcc_mir_select.c:4296`) on the global `mir` after normalizations. A matcher-view/translation hook fits there.

## Plan
1. worktree `/home/dave/dcc-wt/s3p7e-proto` = 9642a17a + flip.patch + env-gated dump of full MirInsn at the matcher entry
   (`DCC_S7E_DUMP`), dump K functions in parent mode (DCC_S7B=5) and flip mode, align, classify edits.
2. Decide K mechanism (S1 re-key / S2 view / S3 digest / S3' positional edit script).

## Milestone 1 (18:50): K mechanism works on all 28 functions
* Tree `/home/dave/dcc-wt/s3p7e-proto` = 9642a17a + flip.patch + scratch adapter in `dcc_mir_machine_emit.c`
  (`mir_kview_apply`, digest `mir_kview_digest`, dump `DCC_S7E_DUMP`, `DCC_S7E_RESTORE`, `DCC_S7E_NOVIEW`) + generated
  `src/dcc/dcc_mir_machine_kview.inc` (by `probe/S3p7e/kvgen.py kp kf <inc> --skip=dot,dit,dct,dpd <names>`; catalan uses
  `catalan-main@1` = 2nd matcher call, where the parent accepts).
* Dumps: `kd.sh kp <proto-dcc> DCC_S7B=5` (parent mode, verified .mac == base on all 26 K apps) and `kd.sh kf ... DCC_S7B=0`.
  `k7an.py kp kf` = per-function diff classes at the MATCHER ENTRY (not at MIR_REPORT): 11 pure-nop, 8 nop+F, 9 with
  extra conversion unaries; NO folds at matcher entry (ln2 is pure nop there). F kinds: deferred increment
  (const 1/binary + t=0 so=0 vs t=2/34), pointer ==/!= so 2 vs 18, char const t=2 vs t=1, conversion t=2 vs 34.
* Result: with the view, all 26 K apps' .mac byte-identical to parent except tpeepi (count_open, 103 diff lines) and
  tpihexb (visit_indices, 296) = the known K-internal growth. Also identical with RESTORE (view transient) and without the
  deferred_* fields in the recipe (so deferred_* MirInsn fields are deletable).

## Milestone 2 (19:35): K + K-internal fully recovered; G ablation done; gate + RG running
* Spilled-selector "semantic kernels" (exact kernels inside `mir_try_emit_spilled_scalar_cfg`, marker
  `;@dcc.mir exact-kernel`) are what tpeepi `count_open` / tpihexb `visit_indices` lose (type-0 increment). Proto wraps
  `mir_try_emit_spilled_scalar_cfg` with the same view (default on, `DCC_S7E_NOSPILLVIEW` off). Now ALL 26 K apps
  incl. tpeepi/tpihexb are byte-identical to the parent (plain). RG flip+view vs base over tests
  (`rg-flipview-vs-base.log`, before the spill hook): K apps identical in plain/stk/nonarrow; -c misses tm, tm1mu;
  -gline misses cobint, tstr (the view needs a per-mode record: MIR differs in those modes; no perf row affected).
* G ablation (`gab.sh`, tables g0 full D / g1 no tags / g2 no INC typing, `DCC_S7E_KEEPALL`): dropping the explicit
  conversions restores the parent code in tcmpval, tfixptr, tldhexx, tc99scpe, tblkptr, tpostcmp, terrno, tregdecl,
  tswblk, tblktern, tforhome (INC typing 3 lines there); tenumshd for_uchar NOT (decided before matcher entry);
  tblkhide/tgenedge/tblkpv/tfuzzscp/tblkcnv crash under KEEPALL (scratch limitation), tfuzzcl6 not generated.
* Twins `tw1.c`: parent function-scope twins pay MORE than parent block (deferred) code; flip block code is
  sometimes worse than the function twin (dead duplicate epilogue after trailing nop; untagged init const).
* Artefacts: `proto-flipview.patch` (flip + view scratch), `view-only.patch` (adapter only, applies to main),
  worktree `/home/dave/dcc-wt/s3p7e-pview` = main + view-only + generated inc (parent + view, dormant).
* Running: `gate-flipview.log` (gate-auto proto full), `rg-pview.log` (rgsplit pview vs base, tests + 10 corpora,
  6 modes).

## Milestone 3 (20:05): GATE flip+view = 43 rows / 20 apps (from 133 / 45): all 90 K rows gone, 0 new rows
* Gate `gate-flipview2.log` (+ `gate-flipview2.runall.log`, rows `rows-flipview2.txt`): unit PASS (after canonical
  digest: struct type ids hashed by layout size; the raw digest failed `test_unused_aggregates_preserve_all_affected_app_code`),
  only runall-stack FAIL = the 43 G rows, identical to S3p7c's G rows (rowdiff: 43 identical, 0 new).
* Views must be recorded per compile configuration: runall builds via dccmake with `-ffloatio -flongio` (MIR of 22
  K functions differs), `-c` differs for tm/tm1mu. Table now 52 records (plain/perf/c/gline dumps `vp-*`/`vf-*`).
  `-gline`: cobint/tstr still differ but only by extra `;@dcc-loc` debug records of the flip (not a kernel issue).
## DONE (21:20): report final, verdict GO-WITH-CHANGES
* Final RG: 13749/13750 files identical in 6 modes; pg02000.c = timeout noise on either tree. No job running.
* Final RG `rg-pview2.log` (pview = main + final adapter + 52 records vs base, 13750 files x 6 modes, local/mint/bee)
  running; replace `RG_FINAL_PLACEHOLDER` in the report with its result, then send the final message.: census + RG(old adapter) done; final RG running; writing report
* Census (`census-cmp.txt`, base vs s3p7e-flip): D.* repairs -64..-92 %, M6/M8 -54..-97 %, but A2/A5 -7..-18 %,
  M1/M3/M5.array_subscript/M11 unchanged; 0 on flip only: A1.mir_ident_symbol_hidden (structural, flip.patch),
  M5.index_load_type, M6.widening. Function sizes: `funclen.py` (named machinery ~2.4 kLOC).
* RG old adapter (`rg-pview.log`): 13750 files x 6 modes, only pg02000.c gline/nonarrow rc (remote timeout on a
  282 KB stress file; local both rc=1 in 7.5 s). Final adapter RG: `rg-pview2.log` (running).
* G ablation perf config: `gab2.sh` (g0 restores parent code in 11 functions; nopdrop variant g1 crashed: inconclusive).
  `census-base.log` (fuzzsplit CENSUS on base). Next: census on s3p7e-flip; RG of FINAL adapter on parent
  (update pview from `view-only.patch` + kvgen); report.
