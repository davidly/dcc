VERDICT: BLOCKING

# KV2 hunting code review: bind/KV2 @ ea798893 (parent 7dcaa282)

Reviewer worktrees (mine; the worker's `kv2` and the parent's `kv2-par` were only read or run): `/home/dave/dcc-wt/cr-kv2` (normal build, clean at ea798893), `/home/dave/dcc-wt/cr-kv2-san` (ASan+UBSan branch), `/home/dave/dcc-wt/cr-par-san` (ASan+UBSan parent, detached at 7dcaa282). Scratch and all reproducers: `/home/dave/dcc-plan/probe/KV2/cr/`.

Three BLOCKING findings. B1 and B2 are output regressions versus the parent (wrong code or a hang on clang-valid programs the parent compiles correctly). B3 is an ASan heap-use-after-free on valid input that the parent compiles clean. B1 and B2 have one shape: the new block-local binding stores a bind-overlay *view* (`is_view`, no frame slot) in `node->sym`, and two return sites in `mir_ident_symbol` (unchanged by the diff) hand it back as if it were a real symbol, where the parent saw `node->sym == NULL`.

## BLOCKING findings

### B1. `mir_ident_symbol` final fallback returns an overlay view: store dropped, program hangs
**File:** `src/dcc/dcc_mir.c` ~1813 (the last `if (node->sym != NULL && strcmp(node->sym->name, name) == 0) return node->sym;` of `mir_ident_symbol`)
**Reproducer:** `/home/dave/dcc-plan/probe/KV2/cr/KV2cr-b01-view-fallback.c` (40 lines; also `r1/va3.c`, `g2/kd0081.c`).
- clang (also MSan/ASan/UBSan clean) prints `95`; the parent (`kv2-par`) prints `95`; the branch (`kv2`) never terminates (ntvcm timeout, rc=124), in both `dcc-peep=true` and `false`. The `w11++` store of a block-local is dropped.
- Confirmed on the worker's real trees with `pred_reg4.sh` (branch differs, parent matches), both peep modes.
**Cause:** For a block-local the parent's `node->sym` was NULL here, so lowering took the name-keyed path. Now `s3p1_ident_use` (called from `p_primary`) overwrites `node->sym` with the overlay view and the old fallback returns it. Every sibling consumer already declines views (`mir_object_eligible`, `mir_inline_ident_symbol`, `dcc_mir.c:5344`), and the new README text says a view "is never an object" and that consumers decline it; this site was missed.
**Fix:** decline `node->sym->is_view` at the fallback.

### B2. `mir_ident_symbol` hidden-symbol branch returns the view: wrong value
**File:** `src/dcc/dcc_mir.c` ~1802-1806 (the `node->hidden_sym` branch)
**Reproducer:** `/home/dave/dcc-plan/probe/KV2/cr/KV2cr-b02-hidden-view.c` (95 lines; also `r2/kh55s.c`, `g2/kh0055.c`, `g2/kf0013.c`).
- clang line 2 = `10`; parent = `10`; branch = `15`, peep and nopeep (`pred_reg4.sh`, worker's trees). Same minimal change: the block-local `uint8_t i` use `s += i` shadows global `i`.
**Cause:** `p_primary` sets `n->hidden_sym = <global i>` and, because the block-local hides it, `n->sym = NULL`; `s3p1_ident_use` then stores the view in `n->sym`. At lowering time the block-local is not replayed yet, so `find_sym(name) == node->hidden_sym` and the branch returns `node->sym`, i.e. the view. The parent returned NULL there.
**Fix:** also decline `is_view` in the hidden-symbol branch.
**Evidence for B1+B2 being the whole regression family:** mutation of exactly these two sites (`&& !node->sym->is_view`, patch `/home/dave/dcc-plan/probe/KV2/cr/mutD-D2-gate.patch`; it contains an unrelated debug env gate, cite only the two `dcc_mir.c` hunks) fixes `h1`, `va3`, `kd0081`, `h3`, `kh0055` and `kf0013` (the last needs both). Rerun of `oraclesplit` on g1+g2 (900 files x default/nopeep) with the mutation: REGRESSION 0 (it was 7 rows, plus 32 DIFF-WRONG rows in g2 alone), one residual DIFF-WRONG file (`ke0073`, see N7: the parent is wrong there too).

### B3. ASan heap-use-after-free in `ast_decl_span_declares_name` on valid input (parent clean)
**File:** `src/dcc/dcc_ast_build.c:2454` (reader), `src/dcc/dcc_ast_sizeof.c` ~83-130 (`sz_noted_decls`, `sz_deferred_ident_type`)
**Reproducer:** `/home/dave/dcc-plan/probe/KV2/cr/KV2cr-b03-uaf-decl-span.c` (a generated program, `g2/kg0063.c`, 690 lines; `dcc -I <repo> -S`).
- Branch ASan build: `heap-use-after-free` read, rc != 0. Parent ASan build: rc=0, no report. clang MSan and ASan/UBSan: clean (valid program). `sansplit` found it on `g2/kg0063.c` and `g2/ke0088.c` in both modes plain and nonarrow (4 findings, 1 site). `ke0088` is valid per clang but the parent cannot compile it at all (`dcc: fatal: MIR emission is required`), so it is not a clean A/B; `kg0063` is.
- Stack: `ast_decl_span_declares_name` <- `sz_deferred_ident_type` (`dcc_ast_sizeof.c:116`) <- `sz_kind`/`sz_visit` <- `ast_sizeof_demote_expr` <- `mir_lower_expr` <- `mir_capture_initializer` <- `capture_vla_alloc` (`dcc_declarator.c:576`) <- `decl_install_local` <- `parse_local_decl_after_type` <- `process_compound`. Freed by `ast_arena_reset` (`dcc_ast.c:94`) from `ast_process_statement` (`dcc_ast_stmt_meta.c:769`); the allocation was an `ast_cond` node from `p_conditional`.
- Shape: a VLA `unsigned char x[4U + ((uint32_t)x & ...)]` that shadows a global `x`, after earlier statements with large ASTs. `sz_noted_decls[]` keeps `const struct AstNode *` pointers to AST_DECL nodes noted by `ast_sizeof_note_decl` (`dcc_mir.c:6049`); `ast_sizeof_reset_stmt` (their only reset) is called from `mir_capture_stmt`, not from the arena reset, so after a statement's `ast_arena_reset` (which frees every block but block 0) a noted pointer into block >= 1 dangles. That latent hazard exists in the parent too, but it is only dereferenced when `sz_deferred_ident_type` runs.
- Why the branch newly reaches it: with a debug trace in `sz_deferred_ident_type` the parent never calls it for the VLA-size `x` (and calls it for `k` three times, with `sym == NULL`), while the branch calls it for `x` with the binding active (`n->sym` set). The binding changes which identifiers `ast_types_deferred`/`ast_ident_symbol` consider unresolved, so a previously unreachable stale read is now live. I did not prove which exact predicate flips; the A/B trace is the evidence.
- A 115-line reduction (`KV2cr-b03-uaf-decl-span-reduced.c`) reproduced on my first ASan build but not after I rebuilt with an env-gated trace print: the failure only fires when the earlier statement's AST spanned more than one arena block, so it is layout-dependent. `g2/kg0063.c` reproduces on both builds. In an unsanitised build the same read hits freed arena memory (the read value is whatever the arena block still holds), so the behaviour is undefined rather than merely a sanitizer artefact.
**Fix:** reset `sz_noted_decls` when the arena is reset (call `ast_sizeof_reset_stmt` from `ast_process_statement` before `ast_arena_reset`), or store the declared-name facts rather than node pointers; and independently keep deferred-identifier resolution unchanged for names whose binding is a view.

## Coverage

| Corpus | Size x modes | Result |
|---|---|---|
| Generated scope-shape programs `g1` (my `gen2.py`, clang-validated) | 300 programs x default/nonarrow/nopeep, `oraclesplit` | 5 REGRESSION rows, one root cause (B1) |
| Generated `g2` | 600 programs x default/nopeep | 2 more REGRESSION rows (`kf0013`, `kh0055`) = B2; 32 DIFF-WRONG rows |
| `g1`+`g2` rerun with the B1+B2 mutation | 900 x default/nopeep | REGRESSION 0, DIFF-WRONG 2 rows (`ke0073` only), OK 634, SAME-WRONG 1164 |
| `rgsplit` (assembly diff vs parent) | 1323 files x 5 modes | only `.mac` diffs; 155 `err` rows = 27 distinct files, classified (N5); 32 `rc` rows (the B1/B2 programs and known timeouts) |
| `sansplit` (ASan+UBSan branch) | 1923 files (g1, g2, tests) x plain/nonarrow, 608 s | 4 findings, one site: B3 |
| ASan census (`test_mir_kview_census.py`, via `python3 -m unittest`) | 60 records (4 spilled, 56 machine) | clean, 28 s |
| ASan `test_mir_kview.py` | 16 tests | clean |
| Wrong-mode firing (`modes.py`) | 25 apps x 10 option sets | no recorded view fires outside the mode it was generated for |
| Perf cells vs CHANGELOG/CSV | 26 cells, 16 rows | exact match |
| `verify-batch.py check --deadcode` (my identical worktree) | | clean PASS, descends PASS, files PASS, deadcode 103 (limit 103) PASS, strays PASS. `gate` FAIL only because the gate history is in the worker's tree, where `ea798893 full PASS clean` is present (twice). `perf` FAIL lists exactly the 16 changed CSV rows, all documented. |
| `timesplit.py` compile time | 1023 files x 3 modes x 5 rounds | TIME PASS: max 2.89x, total 1.033x (N8) |
| Mutation test of the kview tests | M1-M7 | see N2 |

## Non-blocking findings

**N1. `src/dcc/README.md` lines 95-99 are mangled.** "Production function assembly comes only" is followed by the inserted paragraph ("Block-local narrow updates and typed pointer index scaling therefore ... residual performance cells.") and then "from a selected generated MIR candidate." on its own line. The inserted paragraph landed mid-sentence.

**N2. Mutation table (cr-kv2-san, ASan; the 16 `test_mir_kview.py` tests and the census run with `python3 -m unittest scripts/tests/test_mir_kview_census.py`).**

| Mutation | kview tests | Census |
|---|---|---|
| M1: `mir_kview_restore` skips `mir.capacity` | passes (not noticed) | cannot differ: view_capacity == capacity in every record that fires |
| M2: remove the doubling loop in `mir_kview_apply` | passes (not noticed) | passes, ASan quiet |
| M3: allow D>T at the spilled site | passes (not noticed) | cannot notice: no spilled record has D>T |
| M4: refuse D>T also at the machine site | FAIL (2 subtests of the new test) | FAIL |
| M5: stale digest (one hex digit flipped) | passes | FAIL |
| M6: drop the last record | passes | FAIL |
| M7: record 0 never fires | FAIL (11 tests) | FAIL ("tarray/plain: ShowBinaryData did not fire") |

M1-M3 survive. The new test is named "grows", but M2 shows the doubling path is never taken by any test or recorded view (the 4 machine records with D>T, `main` 565->566 x2 and `preprocess` 1428->1429 x2, all have D = T+1 and fit in the existing capacity). No reachable overflow, stale pointer or leak was shown (the read of `mir_kview_apply`/`mir_kview_restore` is sound), so this is NON-BLOCKING. The report-mode digest check does not cover `mir.capacity` or the `mir.insns` pointer; adding both is the cheap honest late-restore test.

**N3. Census test oddities.** `test_mir_kview_census.py` has no `__main__` runner (running it as a script silently does nothing, rc 0; it only works under `python3 -m unittest`), `record_ids` is unused, and the count is checked only against the header and the manifest.

**N4. Validator relaxation.** `dcc_mir_machine_validation_runners.c` ~3096 (`mir_file_io_instruction_metadata`) now also accepts `secondary_offset == (TYPE_INT | TYPE_PTR)` for `MIR_BINARY`, on every run, not only for views. I did not find a program where it hides a bug; flagging it because it loosens a validator rather than fixing the producer of the odd value.

**N5. The 27 distinct `err` files in `rgsplit`.** 5 are the known `cap_*` messages (clang-valid, both compile); `pg02000`/`pc01000` are the known timeouts; the invalid-per-clang files (`s06_*`, `rj11_*`, `nc*_protostat`, `a01_m061`, `m00*`) only changed diagnostic, and `m000968`, `m002252`, `m002463` are invalid C the parent accepted and the branch now rejects (an improvement). `a001864` is clang-valid: the parent wrongly rejects it ("cannot take address of register object", E0921) and the branch accepts it (a fix).

**N6. Hidden third view-consumer effect.** In `ke0073` binding only the pointer local `t` (`uint16_t *t = ga;`, a view with no `has_init`/`decl_pos`) changes the program output (parent 207544/192954, branch 185016/178106, my B1+B2-mutated build 197560/182202, `KV2ONLY=NONE` = parent; clang 203849). Everything is wrong in the parent already (N7), so by the brief's rule it is non-blocking, but it shows views omit fields (`has_init`, `decl_pos`, `pointee_*`, `init_*`, `is_param`) that consumers may read, and `decl_fill_sym_view` sets `is_register` unconditionally where `decl_install_local` sets it only when capturing.

**N7. New parent bugs** (same-wrong, parent and branch print identical wrong output): `/home/dave/dcc-plan/gaps/KV2crx01-vla-sizeof-after-block.c` (84 lines): a VLA `int8_t a[4U + (...)]` after a block that uses `sizeof(a)`, shadowing a global `a`; parent and branch print `337 4595 4591`, clang `338 342 330`. The parent also cannot compile `g2/ke0088.c` (`MIR emission is required`) though it is valid.

**N8. Compile time.** `timesplit.py cr-kv2 kv2-par KV2cr-t --tests` (bee, exclusive claim, 1023 files x plain/g/gline x 5 rounds, log `/home/dave/dcc-plan/probe/KV2/cr/timesplit.log`): `TIME PASS`, max ratio 2.89x (limit 3.0), total ratio 1.033 (limit 1.15), median 1.018, p90 1.165. Per mode: plain max 1.75x (`tforsco.c`), g max 1.22x, gline max **2.89x** (`tforblk.c`, 98.7 -> 285.3 ms). Rows above 1.5x: 9, all small files with block-scoped declarations in `for` bodies, mostly in `-gline` (`tforblk.c` 2.89x, `tforsco.c` 2.86x, `tarray.c` 2.41x gline). It passes only by 0.11 of the 3x limit, and the slowdown concentrates in the construct the change binds; the `-gline` mode costs about 2-3x more than plain on these files, which suggests the binding records are rebuilt or replayed more than once there. NON-BLOCKING by the 3x rule, but worth a look before the next bind step grows the bound set.

**N9. Process notes (hard-rule slips, no side effects).** I used `sed -i` once on my own scratch script and once as a no-op on `/dev/null` instead of the edit tool. One helper (`bisect_names.sh`) started about 26 short-lived processes at once because dash has no `jobs -r`; none outlived it, and no `--hosts` was used anywhere. `kv2`, `kv2-par`, the main checkout and `tests/perf_baselines.csv` were not modified.

---

# Re-review at 1495bfb9

VERDICT: NON-BLOCKING ONLY

(Round 1's first line above, `VERDICT: BLOCKING`, applies to `ea798893` only. B1, B2 and B3 are fixed at `1495bfb9`. This section supersedes it for the head.) Head `1495bfb9` (one commit on `ea798893`), parent `7dcaa282`. My trees: `/home/dave/dcc-wt/cr-kv2` (normal build, clean, detached at `1495bfb9`) and `/home/dave/dcc-wt/cr-kv2-san` (ASan+UBSan, clean). `kv2` and `kv2-par` are untouched and clean. All scratch is under `/home/dave/dcc-plan/probe/KV2/cr2/`.

No BLOCKING finding. The three oracle REGRESSION files are not introduced by the flip: they are one latent PARENT miscompile (new gap `KV2crx02`) whose outcome depends on stale stack content, so it flips with code layout. The fresh 800-program corpus (86% parent-correct runs) has REGRESSION 0 and the sanitizer sweep is clean. Details follow, in the order of the five tasks.

## 1. kc0015 / kf0013 / kh0055: same defect in parent and head (latent parent bug)

**Root cause, identical in parent and head.** A use of an outer-scope name (a global) BEFORE a later declaration of the same name in the same block resolves to the LATER local. The generated code then reads that local's frame slot before anything wrote it. clang prints the global's value; dcc prints whatever the stack held. The minimal reproducer is `/home/dave/dcc-plan/gaps/KV2crx02-use-before-later-local-decl.c`, also `cr2/red/m1.c`: clang prints `70` / `10`, and BOTH parent and head print `11` first (peep and nopeep). That program is the "same mechanism in the PARENT" proof.

The instances:
* `kh0055` `f2`: global `x` used before `int32_t *x = &q;`.
* `kc0015` `f5`: global `a` used in a nested block before the function-level `const int16_t a = ...;`.
* `kf0013` `f3`: globals `j`, `r`, `c`, `t` used before later function-level locals.

**Which resolver mode / branch.** None of the three modes causes it. The bound-ident path (`n->sym` bound to the later view or local) and the name-keyed `find_sym` both pick the later declaration, and both exist unchanged in the parent. The flip only moves frame layout (the reduced `kh0055_r.c` differs from the parent only in `f0`, which does not even run in the failing path: parent `inc hl`, head `inc l` plus sign-extend), and the garbage in the uninitialised slot changes with it.

**Proof that it is stack-content dependent and identical in both compilers.** `cr2/scrubvar.py` inserts a 400-byte `scrub(pattern)` call immediately before the failing call (`cr2/sv/{kc15,kh55,kf13}_{0,85,170,255}.c`). For every pattern, parent and head give the SAME pass/fail:

| file | 0 | 85 | 170 | 255 |
|---|---|---|---|---|
| kc15 | both wrong | both OK | both wrong | both wrong |
| kh55 | both wrong | both OK | both wrong | both OK |
| kf13 | both OK | both wrong | both wrong | both wrong |

A static scan of `T.MAC` (`cr2/red/scan.py`: frame slots read but never written) finds the identical slots in parent and head: kc0015 `f5` [56,57]; kf0013 `f3` [7,8]; kh0055 `f2` [7,8], `f3` [33,34], `f7` [24]. clang MSan+UBSan is clean (rc 0) on all three files and on `m1.c`, so the programs are valid C. The three are LATENT PARENT miscompiles that happen to read a "good" garbage value in the parent layout. They are not flip regressions. (I did not find a variant that restores all three AND keeps the 13 tests; see task 2.)

## 2. Principled fix (negative result)

Patch tried in `cr-kv2` (now reverted): the metadata/incdec hidden branch declines ALL views, so it falls back to the parent's name-keyed resolution (the worker's own suggestion).
* the three oracle files become OK, by layout luck (and the reduced `kh0055_r.c` needs the INCDEC knob as well);
* 3 of the 13 tests FAIL in fast+nopeep: `tfuzzscp` (line 8: `128 6 28` vs `6 6 28`), `tfzscp2` (union lines differ) and `tvarshd2` (line 8: 55 vs 48, `shadow_short`, a block-local `short gv` hiding a global `int32_t gv`, `(1, gv)` typed int32). The other 10 plus `tviewfb`/`tviewhb` pass.

So there is no resolver-only fix that restores the parent's behaviour: the head's AST typing relies on the bound view for these shapes, which the parent got through its own deferred repair. The perf rows were not run for the failing patch. Since the three files are latent anyway, none is needed. The real fix for the three is the KV2crx02 defect itself (resolve a use that precedes a later same-block declaration to the outer symbol), outside this branch.

## 3. Resolver design, `mir_for_step_depth`, call sites

**`mir_for_step_depth`** (`dcc_mir.c:1812`): a plain `static int`, `++`/`--` only around `mir_lower_discarded_expr(node->c)` (~6351). It is not reset in `mir_begin_function`, but it does not need to be: there is no `setjmp`/`longjmp` in `dcc_mir*.c` (the only non-local exit is `fatal`), so it is balanced on every path; the constant-trip unroll (`for (iteration...)`) and re-lowering do `++`/`--` per step lowering. A for-step that contains a call, a nested for, or an inline call: inline-body ASTs are not bound, so they never carry a view and cannot be affected by the depth; a callee's own `for` step is lowered when the callee is lowered (depth is back to 0). I found no path where it stays positive or is read stale. `mir_view_usable`: not a view -> 1; OBJECT -> 0; view of size != 1 -> 1; one-byte view -> `!hidden && (METADATA || depth > 0)`.

**Is "one-byte view only inside a for step" a correctness rule or a perf special case?** It reads as a perf-preserving special case (it keeps `tenumshd`/`tforhome`), but I could not make it produce wrong code outside a for step. Hand hunts compared with clang on parent and head, all `same as clang` in peep and nopeep: `cr2/red/hh1.c` (one-byte block-locals hiding int32/int16/uint8 globals: `++/--/+=` as statements, in conditions, in comma expressions, in nested blocks and switch cases, in `while`/`do`, through an alias pointer), `hh5.c` (compound assignment RHS and LHS pointer chains on block-locals hiding globals), `hh6.c` (member and index stores of const-2-byte to one-byte fields, block-local arrays/pointers hiding wider globals, bool). The `hh2.c` variants `k2`..`k4` (for step with an inline call and a nested for, constant-trip loops, unrolled steps) also match. `hh2` `k0`/`k1` differ from clang in BOTH parent and head: that is a new parent bug, `KV2crx04` below.

**Call sites (22 METADATA spot-checked, 9 read in full).** METADATA sites at ~2715, 2746, 2909, 2938, 3025, 3205, 3223, 3269, 3413 (the ones reading `storage`/`offset`/`type`/dims): every one needs type/shape only; none reads `offset`/`storage` of a view as if it were a frame slot. No mis-classified site with a wrong result. Two classes of sites deserve a note (non-blocking):
* The `== NULL` "not replayed yet" tests (~1873, 2909, 3223, 3252, 3320, 3504 `mir_compound_rhs_deferred`, 3529 `mir_pointer_chain_deferred`, 4763 `MIR_VLA_SIZE` flag 16) ask an object-identity-like question ("has this local been replayed?") but use METADATA, and a view now answers "yes". The deferred path they used to select is skipped for bound block-locals. `hh5.c` and the g5/g6 corpora (compound assignment with block-local RHS/pointer chains) show no wrong result; the VLA case is the known parent bug `KV2crx01`.
* Raw `->sym` consumers outside the resolver, not in the worker's 31-site table, now see views where the parent saw NULL: `dcc_mir.c` ~3089 (`mir_index_result` element size), ~3268, ~3423, ~4853 (index array symbol), ~5430 (the deferred-byte-store special case: `node->a->a->sym != NULL` is now always true for a bound block-local, so the "block-local base resolved during replay" shortcut is no longer taken for bound locals). `hh6.c` exercises ~3089/~4853/~5430 (member stores `s.b = 300`, `s.c = 0x1234`, `sa[0].b = 258`, block-local arrays hiding wider global arrays) and matches clang. Views omit `has_init`, `decl_pos`, `pointee_*`, `init_*`, `is_param`; no consumer at these sites reads them. The AST_IDENT load (~4801) now uses `metadata->type` where the parent used `node->type`; no probe or corpus run produced a wrong result from that difference.

## 4. Fresh generated corpus (`cr2/gen3.py`, different generator and mix from g1/g2)

`gen3.py OUT COUNT SEED` (create-tool generator): hidden globals by one/two/four-byte/pointer/array block-locals; `++/--/+=` of one-byte block-locals inside and outside for steps, in conditions, comma expressions, nested blocks, switch cases; for-init locals; narrow typed compound assignment; optional qualifiers (`GEN3_QUAL`).

| corpus | programs | validity (clang strict + ASan/UBSan) | oracle head vs parent (default,nopeep) |
|---|---|---|---|
| g3 (seed 7) | 800 | 800 valid | REGRESSION 0, FIX 0, MODEDIV 0; 82% of runs SAME-WRONG (parent bug KV2crx03/04) |
| g5 (seed 23) | 800 | 800 valid | REGRESSION 0, DIFF-WRONG 0, MODEDIV 0; 1112 SAME-WRONG, 488 OK of 1600 |
| g6 (seed 31, array/long for-init hiding removed) | 800 | 800 valid | REGRESSION 0, FIX 0, DIFF-WRONG 0, MODEDIV 0; 1374 OK, 226 SAME-WRONG of 1600 (parent: 1374 OK, 154 TO, 72 WRONG; head identical per run) |
| g4 (seed 11, qualifier mix) | 400 | 400 valid | not run (validity only) |

* The first two corpora have low power: most programs hit parent defects that the parent and the head share. The reductions of those SAME-WRONG programs gave two new parent bugs: `KV2crx03` (a scalar for-init local hiding a global ARRAY: loop condition/step use the array, `y < 5` is never true, loop runs 0 times; clang `9 19 9 509`, parent and head `4 4 4 4`; `/home/dave/dcc-plan/gaps/KV2crx03-forinit-hides-global-array.c`) and `KV2crx04` (a for-init one-byte local hiding an `int32_t` global: `for (uint8_t gl = 1; gl != 4; gl++)` never terminates; hiding an `int16_t` or `uint8_t` global is correct; `/home/dave/dcc-plan/gaps/KV2crx04-forinit-byte-hides-global-long.c`). Neither is a regression: parent and head agree in every mode. g6 therefore avoids those two shapes, and has 86% parent-correct runs (687 programs OK in both modes in both trees).
* **g6 REGRESSION count/rate: 0 / 1600 runs (0.0%); head-OK where the parent is OK: 1374 / 1374; SAME-WRONG 226 (14%), every one identical class in parent and head.** The earlier "decline views at both sites" mutation comparison was not run (not cheap: needs the 13-test regate).
* `sansplit.py cr-kv2 KV2cr2g6 --extra g6 --modes "plain: nonarrow:-fno-narrow g:-g" --timeout 120`: `SAN PASS: 2400 compiles (800 files x 3 modes), no sanitizer finding`. No new finding.
* `rgsplit.py cr-kv2 kv2-par KV2cr2g6 --no-tests --extra g6 --modes "plain: nonarrow:-fno-narrow g:-g" --stats`: 1797 DIFF lines, ALL of kind `mac` (the flip changes generated code: plain/nonarrow 194 of 800 identical, `g` 215 of 800, net +901 lines in 10.1M); there is NO `out`, `err` or `rc` DIFF, and rc is 0 for 800/800 files in all three modes in both compilers. (`RG FAIL` is only the raw-MAC comparison.)
* Hand hunt, as in task 3 (hh1, hh5, hh6): all `same as clang`.

## 5. B3, new tests, M1-M3, docs

* **B3.** Under the head ASan+UBSan build, `g2/kg0063.c` compiles rc 0 with no report; `g2/ke0088.c` gives rc 1 `MIR emission is required`, identical to the parent (no sanitizer output). All six `ast_arena_reset` sites now call `ast_sizeof_reset_stmt()` first. The sansplit above (2400 ASan compiles) is clean too.
* **New tests.** `tviewfb` and `tviewhb`, compiled with the `ea798893` compiler (`probe/KV2/r5/mut`) and run under `ntvcm`, FAIL in peep and nopeep (`tviewfb` times out; `tviewhb` prints `14` where the baseline has `10`, and more lines differ). Compiled with the head compiler they PASS in both modes (`cr2/vt/`).
* **13 existing tests** (`tblfcons tblkfcn tcommapd tcommbk tfuzzblk tfuzzcl4 tfuzzscp tfzblkp tfzscp2 tlocext2 tppasg2 tppasgn tvarshd2`): pass on the head (runall `full --extended`).
* **Perf cells.** The CSV diff head vs parent is exactly 26 changed cells in 16 rows (tblkcnv 2, tblkptr 1, tblkpv 1, tblkword 1, tc99scpe 3, tcommbk 4, tenumshd 2, terrno 1, tfixptr 2, tforhome 1, tfuzzcl6 2, tfuzzscp 1, tfzscp2 1, tpostcmp 2, tswblk 1, tregdecl 1) plus the two appended rows `tviewfb`/`tviewhb`: the documented 26. `runall --apps` over those 16 rows plus `tarray`, `tviewfb`, `tviewhb` (`--mode full --extended`): `Regressions: 0`, performance passed. I also parsed the 26-row table in `CHANGELOG.md` and compared it cell by cell (row, column, parent value, head value) with the CSV diff: identical sets and values (26 = 26). `tarray` is unchanged in the CSV; the Round 5 WIP's `tarray` cells are not present. (The worker's "no `tfuzzcl6`" parenthesis in Round 6 is loose: `tfuzzcl6` is two of the documented 26 cells at its approved values.)
* **M1-M3 (kview mutations, `cr-kv2-san`).** The new `test_machine_view_grows_far_beyond_current_capacity` and `test_spilled_view_larger_than_lowered_mir_is_refused` now catch all three: M1 (restore skips `mir.capacity`) and M2 (doubling loop removed, UBSan "insufficient space" store) by the "grows far" test, M3 (allow D>T at the spilled site) by the spilled test. The census stays OK under each; the tree was restored and rebuilt clean. (My first M2 run was invalid because I raced `edit` against `git checkout`; the re-run is the one counted.)
* **Docs.** The README paragraph mangle is fixed (`src/dcc/README.md` ~92-98 reads correctly). Stale architecture paragraph: see N10.
* **Dead code.** `bin/deadcode.sh cr-kv2` reports 103 entries at `1495bfb9` (limit 103; no increase).

## Non-blocking findings

**N10. Stale architecture paragraph.** `docs/docs/en/appendix/00-architecture.md` lines ~252-254 still say "The hidden-global branch of `mir_ident_symbol` returns the identifier's own bound symbol when it names the identifier, keeping `*(p + 3)` on a block pointer that hides a global array...". At `1495bfb9` `mir_ident_symbol` is the OBJECT accessor and declines views; that behaviour now belongs to `mir_ident_metadata_symbol`. The document says nothing about the accessor split, the one-byte-hidden exception or the INCDEC for-step rule. `1495bfb9` did not touch it.

**N11. Tautological check.** The new `if (mir.insns != saved->insns || mir.capacity != saved->capacity) fatal(...)` at the end of `mir_kview_restore` (`dcc_mir_kview.c` ~910) can never fire in unmutated code (the assignments are made just above); it only exists to be caught by M1. Harmless.

**N12. Generator guards removed.** `scripts/kview-gen.py` dropped two `fail()` guards ("no counterpart in T" and "needs an opcode override") in favour of nop-template overrides that carry the opcode. The generated `.inc` is byte-identical, so there is no current effect; a future template that needs the guard would now be accepted silently.

**N13. New parent bugs (same-wrong, not regressions).** `/home/dave/dcc-plan/gaps/KV2crx02-use-before-later-local-decl.c` (the cause of the three oracle rows), `KV2crx03-forinit-hides-global-array.c`, `KV2crx04-forinit-byte-hides-global-long.c`, next to the earlier `KV2crx01`.

**N14. Process notes.** I used `sed -n`/`cut` on logs only; no file was written by a shell redirect except tool output logs under `cr2/`. Two stray dccmake logs landed in my own `cr-kv2` worktree root from a `cd`; they were removed (`git status` is clean). `cr-kv2` and `cr-kv2-san` are left in place for re-use (`git worktree remove --force` them when done). No `--hosts` was used, at most 4 local processes at a time, `kv2`, `kv2-par`, the main checkout and `tests/perf_baselines.csv` were not modified.
