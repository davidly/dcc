# S3p6a Phase 0b: ident disagreement classification, barrier classes, fallback causes, shapes, Phase 1 plan

Base: `f66c3600` (S3p1 rework 3; already an ancestor of `main`). Prototype: scratch worktree `s3p6a`, env mode `DCC_S6A` (bits in `S3p6a.md` plus: 128 ais returns the record, 256 trace, 512 skip barrier rows at ais, `DCC_S6A_SEL` cause mask 1 B--, 2 BH-, 4 B-X, 8 BHX, 16 --X, 32 unborn, 64 other). Nothing committed. Patch refreshed at `probe/S3p6a/s6a.patch`.
Corpus: 5665 files (tests + `S3p1/cr,cr2,cr3`, `S3p3a/cr`), rgsplit; oracle = `oraclesplit.py --tests` (clang vs dcc run output).

Note on a retracted number: the earlier `DCC_S6A=139` runs were vacuous (bit 4 missing); not cited.

## A. `ast_ident_symbol` disagreements

Census4: about 2.4% of calls disagree (live.DIFF 76.6k, unborn.DIFF 82). Sample of 1541 diffs, classified by (bound = `decl_id>0`, hidden = scope holds a hiding decl, X = barrier class):

| cause | share | what happens | RIGHT answer | flip changes output? |
|---|---|---|---|---|
| B-- bound, plain | 992 (64%) | `n->sym==NULL` (block local is in the bind overlay / pending), name path `find_sym` misses, returns NULL; consumers (`ast_expr_type_for_sizeof` :210, `ast_expr_base_ident_unresolved` :477, `ast_expr_is_array_decay` :73, `p_postfix_tail` :1150, classify :1256/:413, `p_unary_operand` :1309) guess `TYPE_INT` (counter `A5.ident_type_int`) | NEW (true type). OLD is a wrong guess that often happens to work. Repro: `tests/ln2.c:18` `long v=a[i]+b[i]+carry` in a for body | yes: 49 plain files (gline 547, extra `;@dcc-loc` lines) |
| BH- bound, hidden | 15 | same, hidden by block enum/other decl | NEW | yes: 3 plain files (gline 103) |
| B-X / BHX bound, tagblock | 520 | same, block holds a K_TAG/K_ENUM row | NEW | yes: 596 plain files (gline 1627) |
| --X not bound, barrier | 10 | anonymous-struct locals, extern, funcptr, array: no Sym at ident build | NEW (record says local) | yes: 48 plain files |
| unborn | 4 (82 in census) | ident of a not-yet-declared name | both agree after the flip | **0 files: neutral** |
| other (`none.oEARLIER`, 25 in `cr2/m6/s06_m069.c`; 3 B--) | rare | record says global/enum, the name path finds an earlier-keyed local | not decidable: `s06_m069.c` is a syntax-broken rejected-statement fuzz file (`struct Ops o = { .fn = inc, .k = 2 ;`), clang rejects it. A well-formed shape (`shapes/earlier.c`, enum + later `for (long a)`) is SAME vs clang on the base | 8 plain files (4 in `cr2/m6`) |

RG with the real flip (`DCC_S6A=143`, 8 modes): 6132 diffs in 1846 files (plain 694). With barrier rows skipped at ais (`655`): 954 diffs, 557 files (58 plain).

### Is the flip correct? Oracle (tests, default+nonarrow modes)

| flip | oracle result |
|---|---|
| all causes incl. barrier (143) | **8 REGRESSION** (tblfcons, tcommapd, tfuzzblk, tfuzzcl3, tfuzzcl4, tfuzzclo, tfuzzscp, tppasgn), 0 FIX |
| barrier skipped (655) | 7 REGRESSION (same without tfuzzclo), 0 FIX |
| SEL=1 (B--) | 6: tblfcons tcommapd tfuzzblk tfuzzcl3 tfuzzcl4 tppasgn |
| SEL=2 (BH-) | 1: tfuzzscp |
| SEL=12 (bound tagblock), 16, 64, 32 | 0 |

Root cause of the regressions: NEW hands consumers the true type, which exposes latent bugs on the typed path. Example `tests/tblfcons.c`: `short b=-3; result = b + 1.0f;`. OLD emits `call __fif` (int to float) because the guessed `int` takes the convert path. NEW sign-extends `b` to a long (`rlca/sbc a,a/ld d,a/ld e,a`) and adds it as float bits: 7fc00000 instead of c0000000 (the test is named "block integer operands keep numeric float conversions"). The record answer is right per C, but the arithmetic-conversion code for an ident whose Sym is a narrow integer is wrong. T1's `flip_unseen/flip_hidden/A5.ident_type_int` findings are the same thing.

### Verdict A

* `ast_ident_symbol` can NOT be flipped output-neutrally in S3p6b. Only the unborn class is neutral (0 files). Every bound class changes output (about 650 plain files) and 7 tests regress until the typed-path conversion bugs are fixed (tblfcons, tcommapd, tfuzzblk, tfuzzcl3/4, tppasgn, tfuzzscp: each needs its own root cause in the typed arithmetic path). That is T1/S3p7 work, with the gline `;@dcc-loc` additions as an accepted side effect.
* S3p6b can still use the record where it is neutral: the four readers (S3p6a) and the unborn class. The `ast_ident_symbol` flip proper should be the first deliberate-change step (call it S3p7a) after the typed-path fixes.
* What the flip lets S3p6c delete, after it and after barrier removal (S2e8b): `hidden_sym` (5 in build, 4 in mir, 3 in s3p1, 1 ast.c, 1 ast.h), `hides_enum` (3 + 2 in bind audit), `ast_block_decl_hides` (6, all build), `ast_block_decl_binding` (3), `ast_block_enum_value` (3), `ast_block_decl_is_array` (3), and the bind overlay lookups `ast_bind_overlay_find` (4 files). None of these is deletable earlier: each is still the source of the OLD answer for the bound classes.

## B. Barrier classes

Using the record at ident build (mode 43 = USE incl. barrier + readers, no ais flip):

* oracle: **0 REGRESSION, 0 FIX** (tests; `tblkdtag`, `tblkhide`, `tlocanon` OK both sides; `tbdos tbios tforsco tgnarly tfpraw` have no clang oracle, NOORACLE);
* RG: 315 plain files change (gline 364). So including barrier rows is correct-by-oracle but a deliberate output change; it is not neutral. Not folded into S3p6a.

| class (ident-build disagreements) | root cause | right answer | smallest change | neutral? |
|---|---|---|---|---|
| unborn.none, 79: anon struct/union locals in blocks / for-inits (`tlocanon` 33, `tfpraw` 28, `tlocansz` 13, `torascop`, `tptrcasg`, `tszderiv`, `tfuzzclo`) | declaration span is a barrier span: not bound (`decl_id=0`) and not installed when the ident is built; MIR resolves by name later | record (it is a local) | S2e8b native pre-pass for anonymous/multi-tag/typedef/static_assert spans (r5b l.127) so rows get a live Sym; then USE | no (S7) |
| live.none 13 + live.hidden 4 (tagblock: `tblkdtag` 5, `tblkenum`, `tforinit` 3, `tfwdtag` 3, `tgnarly` 2, `tblkhide`, `ts3p1`, `tscpext`) | Sym is live (overlay/`locals[]`) but `n->sym` NULL at build; setting it moves consumers to the direct-sym path | record | USE incl. tagblock; `tblkdtag` MAC changes (frame -30 to -28, operand order), runs SAME vs clang | no (S7, 315 plain files) |
| funcptr 10 (`tbdos`, `tbios`, `tstfptr`) | funcptr locals have no `n->sym` at build | record | USE; MAC changes (336 / 137 diff lines) | no |
| extern 1 (`tforsco` `fn`), array 1 (`tptrarr` `tmp`) | extern/array row classes are conservatively barrier | record | drop these two classes from `barrier_class()`; USE | no (`tforsco` 1564 diff lines) |
| rjm / rj / `cr2/m6` | rejected-statement replay (`s06_m069` family, fuzz files with deliberate syntax errors) | not oracle-checkable (clang rejects) | keep as counted fallback class | n/a |

Bug found on the way: `gaps/S3p6ax290.c`. A `for` body under a hiding block-scope `enum { v = 2 }` that declares both `static char cb[4]="abc"` and `char loc[]="inner"` under-allocates the frame (`ld hl,-6` but locals at `ix-10`), prints 293 where clang gives 629. Pre-existing (reproduces at `dfc5696d` and `f66c3600`, peep and nopeep), not fixed by the record answer; same tagblock barrier class.

## C. Other fallback causes

* **Inline clones (52 reader fallbacks):** every one is a synthetic `#itmpN` ident created by `clone_inline_expr` (`dcc_ast_capture.c` ~450/460, `ast_new` + `ast_row_copy`) or `mir_clone_inline_expr`. They never get a `rec` (rec is set only in `g_ast_arena` / `g_ast_init_arena`). Smallest change: mark them at creation with a synthetic class (`rec = -2`) so the reader treats them as an exact by-name class, so fallbacks go to 0 with no clone map. The S3p4 clone map (`bind/s3p4` `356a66e0`, `s3p4_ident` keyed by callee Sym + `src->pos` + name, only kept inline bodies, `Sym.s3p4_rec`) is the right tool for params/locals of the callee later (p10, a caller-local capture of a callee global, is fixed only in the MIR clone: S3p7); it is not needed by S3p6a. Neutral.
* **Scan 1 (357 in `cap`):** the S3p1 rows are produced during scan 1 (`g_s3p1_pass = S3P1_SCAN1` in `scan_function_body`, `dcc_func.c` ~3771), and `range_lookup` needs the final sorted rows (`scope_end` is final at block close). So a scan-1 reader cannot get a record identity independent of the producer's live scope. Options: keep scan-1 readers on the name path as a counted class (S3p6a), or add a post-scan-1 consumer (S3p7+); no reason to do the latter now. Sequence: SCAN1 then OUT then GEN (`dcc_func.c` 3771/3773/3820/3847, `s3p1_func_end` 3848).

## D. Shape probes (`probe/S3p6a/shapes/`, 8.3 names)

`knr.c` (K&R params), `macdecl.c` (macro-expanded declarators), `cmplit.c` (compound literals in initializers), `strinit.c` (string-literal initializers), `rejstr.c` (rejected-statement replay with a string initializer: block enum `a`, `for (long a ...)`, static string and int pointers), `locext.c` (local externs), `desinit.c` (designated initializers), `earlier.c` (enum then hiding `for (long a)`).
Results: all 8 SAME vs clang (`chk.sh peep`) on the base; rgsplit 8 modes incl. `g`, `gline`, `audit`, `ver`, default prototype mode: **RG PASS 7 files x 8 modes identical** (earlier.c added after; same shape family); `oraclesplit --extra shapes` (modes 143/655): all OK, no regression from shapes.

## E. Phase 1 plan

Scope (neutral, deletion-free): `short rec` in the AstNode padding; producer sets rec at ident build for `g_ast_arena` / `g_ast_init_arena`; function marked `incomplete` (all readers fall back) when it would exceed 32766 rows (+ a unit assert/test using a generated function with 33000 locals/rows); `#itmp` clones marked `rec = -2`; the four readers (`cap`, `szcnt`, `szfor`, `mir`) read the record with counted fallbacks (barrier, scan-1, clone, rejected-statement) and a counter for each; `ast_ident_symbol` NOT flipped (S3p7a); barrier USE NOT included.

Sequence:
1. Rebase onto `main` (contains `f66c3600`); recreate the patch from `s3p6a.patch`, drop the env gates, drop the `ais` macro wrapper (S3p7a material), keep counters.
2. Build; `./m.sh` equivalents; smoke on shapes.
3. Gates: `rgsplit.py` 8 modes (`plain g gline stk nonarrow audit ver c`) zero diffs with `--extra` the four corpora and shapes; `fuzzsplit.py` tallies BLK1 160-161 ok + 0-1 INVALID, BLK2 171/29, FLT 118/2 INVALID, FRONT 34; `timesplit.py` perf zero-diff; deadcode 103; MIR host tests 7/7; debugger host tests 10/10; `oraclesplit.py --tests --extra shapes` no REGRESSION; `--leak-check`; `verify-batch.py check`.
4. `python3 ~/dcc-plan/bin/prove.py <wt> <parent-wt> S3p6a --type refactor` (parent = the `main` head used for the rebase).
5. Report counters: every reader class (record hit, barrier, scan-1, clone, rejected-statement, overflow) with totals over the corpus.

Decisions for the orchestrator: (a) `ast_ident_symbol` flip and barrier USE are output-changing (about 650 and 315 plain files) with 7 oracle regressions from typed-path bugs on the flip; propose a separate S3p7a (typed-path conversion fixes first, then flip, with `;@dcc-loc` gline changes accepted); (b) S3p6c deletions wait for that plus S2e8b.
