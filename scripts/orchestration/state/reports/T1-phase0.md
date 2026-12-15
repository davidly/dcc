# T1 Phase 0 report (scratch experiment; never merged)

Worktree `/home/dave/dcc-wt/t1`, branch `scratch/t1` (WIP head `b3c18eaa`, parent snapshot `/home/dave/dcc-wt/t1-base` = main `d22955a0`).
Patch of everything against the parent: `probe/T1/flip.patch` (10 files, +381/-7). Artifacts under `probe/T1/`.

## Verdict (rows 1-2 decide "COMPLETE")

| call | result |
|---|---|
| Row 1 (guess coverage the flip cannot reach) | **NO-GO for the word COMPLETE.** The flip reaches only the ident nodes of the bound build arena that have a visible bound record. 91% of all guessed-ident reads in `tests/` (76-78% on BLK1/BLK2, 86% on FLT; counts are inflated by repeated scratch rebuilds of the same code) are in arenas with no bound records: the frame **scan** arena, the three **narrowing** scratch arenas, the **inline-callee** arena and the **initializer** arena. These decide frame size, `is_narrowed_for_counter`, inline expansion and initializer codegen, so the flip is a half-state for them. The brief's allowed residue named only inline-callee and scratch narrowing; the scan arena (frame sizing) and the initializer arena are NEW and must be added, or bound, by the orchestrator's decision. |
| Row 2 (must-change-together list) | **GO** for the bound arena: the field list and reader list below are exhaustive for the flipped nodes (one name-keyed interception plus the 5 in-build bypass sites plus the MIR swap). Two residual direct readers are not intercepted (listed). |
| complete-flip-constructible | **PARTIAL** (bound arena: yes, tripwire proves zero guess reads on flipped idents; scratch/scan/inline/init arenas: no without forward binding, which is S3 design work, not T1). |

The experiment can still be run as "complete for the bound arena" and reported with the itemised residue. The measurement protocol was NOT started.

## Row 8: scratch build neutral with the flip off (PASS)

| check | result |
|---|---|
| `T1_FLIP=0` RG, 997 files x 5 modes, scratch vs parent | identical (`rg-off.log`: "RG PASS: 997 files x 5 modes identical") |
| same with `DCC_BIND_STATS=1` | all 3553 differences are the BIND-STATS lines on stderr (`err`); .MAC identical (`rg-off-stats.log`) |
| after the last edits (site switches) | 60 tests files re-compared flip-0 vs parent: identical (tassert only differs when the path differs, as expected) |

Switch ON, RG vs parent (`rg-flip{1,2}.log/.diffs`), all differences are `mac` (no stdout/stderr/rc change, no ICE, no compile failure):

| mode | diffs | files | note |
|---|---|---|---|
| `T1_FLIP=1` (unseen + hidden idents) | 310 | 89 | gline 89, g 47, plain/stk/nonarrow 58 each (58 files change code; 31 change only `-g`/`-gline` debug lines) |
| `T1_FLIP=2` (also live idents) | 315 | 90 | + `tests/tfisttc.c` |
| S2d1 half flip, for scale | 157 | 51 | not neutral either |

Cause per differing file (`bisect.py`, `bisect-flip1.tsv`, one mode per file, `T1_OFF` bisection):

| class | files | meaning |
|---|---|---|
| node `n->sym` = view (site `hook_sym`) alone restores the parent | 65 | every AST reader that reads `n->sym` directly or via `ast_expr_type_for_sizeof` sees the true type |
| name-keyed `find_sym` interception alone | 20 | 18 x `ast_ident_symbol`, 1 x `ast_callable_expr_prototype`, 1 x `ast_divmod_fuse_compound`+`ast_value_is_plain_int_uncached` |
| in-build bypass sites (`by_form`, `lvalue_rev`, `reverse`) | 0 sole causes | present but never decisive alone on RG |
| needs several sites | 4 (`tfuzzcl2/4/o`, `tfuzzscp`, -g) + 1 (`tptrblk` gline) | not minimised |

## Row 1: guess coverage (census; flip OFF, default config)

`DCC_BIND_STATS` census, tests = 639 apps, BLK1/BLK2 = 200 each, FLT = 120 seeds (118 compile), FRONT = 34 seeds (`probe/T1/census-off.tsv`, `census2-off.tsv`, `census-summary.txt`, `census2-summary.txt`; FLT/FRONT via `census2.py`). Counter `T1.g.ident_type_int.<cause>` = reads of `ast_expr_type_for_sizeof` that fell back to `TYPE_INT`. Causes are by the arena/record state of the ident node.

| cause | meaning | tests | BLK1 | BLK2 | FLT | FRONT | on flip |
|---|---|---|---|---|---|---|---|
| `flip_unseen` | bound record, ident parsed before decl was installed | 16060 | 23135 | 24215 | 2862 | 114 | **covered** |
| `flip_hidden` | bound record, outer sym was the guess | 191 | 6229 | 6042 | 203 | 12 | **covered** |
| `norec_scan` | frame-size scan arena `ast_scan_for_stmt` (dcc_func.c 3004/3019), `scan_mode 2`, unbound | 22300 | 43826 | 43232 | 7880 | 184 | residue: sizes frame, `#dmq/#dmr` temps |
| `norec_narrow_for` | static scratch arena of the for-counter narrowing pre-scan (dcc_func.c ~2879) | 103342 | 37491 | 32855 | 7047 | 300 | residue: `is_narrowed_for_counter` |
| `norec_narrow_array` | array narrowing scratch arena (~2738) | 9882 | 0 | 0 | 0 | 36 | residue |
| `norec_narrow_scalar` | scalar narrowing scratch arena (~2834) | 798 | 700 | 784 | 834 | 0 | residue |
| `norec_inline` | `g_ast_inline_arena` (dcc_func.c 431/660/866) | 30113 | 10017 | 10680 | 1094 | 116 | residue (inline-callee) |
| `norec_init` | `g_ast_init_arena` initializer replay | 46 | 2463 | 2022 | 180 | 2 | residue (S2e10) |
| `norec_barrier_tag` | span after an unbound tag-defining barrier | 233 | 0 | 0 | 0 | 0 | residue (S2e8b) |
| `norec_nonobject` | record exists but not an object (function/typedef/tag) | 61 | 337 | 289 | 30 | 0 | residue (S2e12 funcptr/row, function decls) |
| `norec_none` | enumerators and implicitly declared functions: no `Sym` by design (probe `t1en.c`: EA, EB, g) | 238 | 8233 | 6836 | 1840 | 48 | not a guess of a declared object |
| total | `A5.ident_type_int` | 183264 | 132431 | 126955 | 21970 | 812 | |

With `T1_FLIP=1` (`census-on1.tsv`, `census-compare.txt`): `A5.ident_type_int` 183264 -> 167013 tests (-9%), BLK1 132431 -> 103037 (-22%), BLK2 126955 -> 96680 (-24%); `A5.sz_deferred_*` fall to 8 / 0 / 0 (declined 4915 -> 8); `A2.base_unresolved` 39837 -> 30989 tests; **`T1.g.*.flipped` counters = 0 everywhere** (no guess read ever hits a flipped ident: the tripwire is clean). `A1.hidden_sym` is counted before the hook and does not move (use the `T1.c.*` counters instead). Flipped idents: 6884 tests, 10583 BLK1, 10917 BLK2. Remaining `A2.*`, `A4.*` reads are on the same residue arenas (T1.g.base_unresolved: norec_narrow_for 20442, inline 3902, scan 5450 in tests; flipped 8849 -> 0).

Other residue families the census cannot count on non-flipped idents, itemised, not chased: barrier spans of anonymous / multi-tag / typedef / `static_assert` (S2e8b); initializer-built idents (S2e10); static names of 51-62 chars (S2e11); field-collision / function-pointer / row-pointer (S2e12); `peek_simple_unary_type` token-level peek in `dcc_expr.c` (`A7.peek_differs` 9160 tests / 24226 BLK1, unchanged by the flip; it feeds `peek_type`, a build-time reader of the guess that is not interceptable by node); inline-callee idents.

`is_narrowed_for_counter` census per perf app (BUG-110 / C1 question): NOT measured in Phase 0 (needs the perf run); the narrowing scratch arenas are the reason the flip cannot move that decision, so the measurement will compare `is_narrowed_for_counter` flip vs parent in P3.

## Row 2: fields derived from the guess, and readers

Fields set in `p_primary`/builders from the guess that must change together for a flipped ident (implemented): `n->sym` (view), `n->hidden_sym` (NULL), `n->hides_enum` (kept as the parent computed it; the enum pin stays), row binding `ast_row_bind_ident`, and the build-time readers `ast_integer_by_form`, `ast_lvalue_subscript_reversible`, `ast_reverse_subscript`, `ast_expr_type_for_sizeof`, `ast_expr_base_ident_unresolved`, `sz_deferred_ident_type`, and derived `n->type`, `operand_type`, `deferred_types` (binary/cond), `peek_type`. `AstNode` gains `bound_rec`, `t1_cause`, `t1_psym` (scratch).

Readers:

| class | where | covered by |
|---|---|---|
| name-keyed `find_sym(<node>->sval)` | `dcc_ast_classify.c` 26, `dcc_ast_stmt_classify.c` 22, `dcc_ast_support.c` 34, `dcc_ast_metadata.c` 1, `dcc_ast_stmt_meta.c` 1, `dcc_ast_capture.c` 1, `dcc_licm.c` 1, `dcc_expr.c` 1, `dcc_func.c` 1; `ast_ident_symbol` ~28 callers | ONE pointer-keyed interception `find_sym_at` (`T1.flip.reader.<fn>` census: 49 distinct readers hit; heaviest `ast_ident_symbol` 37727/63674/66059, `ast_ident_is_const` 27632, `ast_validate_symbols_in` 6865, `ast_const_integer_fold` 3037/8068, `ast_value_is_*_uncached`, `ident_supported`) |
| direct `->sym` readers, AST side (~25) | `dcc_ast_build.c` 208, 551-558, 673, 969, 1178-1180, 1200-1208 (callee `has_proto`, function idents, never flipped), 1383, 1997; `classify.c` 1237; `metadata.c` 40-43, 101-110; `sizeof.c` 150, 182 (`sym == NULL` = deferred), 489; `stmt_meta.c` 163 (AST_FOR); `support.c` 1595, 1609, 1656; `capture.c` 478 (clone copies `sym`) | the hook sets `n->sym` = view; they read type/storage only (view-complete, row 3) |
| direct `->sym` readers, MIR side (~36) | `dcc_mir.c` 1713-1715, 1794-1804, 2057-2075, 2640, 2686, 3012, 3099-3107, 3191, 3269, 3339, 3999, 4016, 4783, 4847, 5327-5359, 5639; `dcc_mir_spilled_cfg.c` 29242-30167 | read `offset`/`name`/pointer identity, which the view lacks. `mir_capture_stmt` swaps flipped nodes' `n->sym` back to the parent state (`t1_psym`) around `mir_lower_stmt` (the single MIR entry: `stmt_meta.c:571`, `dcc_stmt.c:106`); MIR files use the live `find_sym` |
| NOT intercepted (left on the live table / guess, listed) | `dcc_ast_capture.c:288` (`find_local`), `dcc_ast_sizeof.c:275` (`sz_ident_is_counter`, identity compare) and `:912`, `dcc_mir.c:1963`, `:2063`, `dcc_array_narrow.c:1049`, `peek_simple_unary_type` | post-replay or residue; none changed RG output |

## Row 3: view completeness vs installed Sym

| field | state | evidence |
|---|---|---|
| `type`, `storage`, `size`, `is_const_value`/`const_value`, `is_array`, `array_len`, `elem_size`, `dim_count`/dims, `is_vla`, `is_volatile`, `pointee_*volatile*`, `is_register`, `is_narrowed_for_counter`, `is_funcptr`, funcptr snapshot, `ptr_dim_count`/`ptr_elem_size`, `arrlen`/`total_elems`/`bytes`, `elem_stride`, `is_extern`, `vla_pending` | equal | `audit_symbol` AUDIT_EQ lists (dcc_ast_bind_audit.c 1147-1277), proven on the corpus under `DCC_BIND_AUDIT=1` |
| `offset` | view = 0, installed = frame offset | `T1.view.diff.offset` 4075 tests / 11017 / 11103 / 2019 FLT: expected; AST readers must not read it (RG never shows an offset-dependent decision once MIR is swapped back) |
| `name` | view = source spelling, installed = `internal_name` (renamed) | `T1.view.diff.name` = every publish (4219 tests); interception compares `name == internal_name` |
| `link_name` | statics: view empty | 142 / 6 apps tests; `t1st` probe: same .MAC as parent |
| `is_defined` | extern block decl differs | 1 tests, 2 FRONT |
| `vla_size_offset` | VLA size slot not allocated in the view | 47 tests, 615 / 629 BLK |

No other field differed at publish. The gap fields are all MIR/frame fields, reached only through the swap.

## Row 4: statics / folded const / VLA / extern / funcptr / struct tag probes

Probes `probe/T1/t1{st,cn,vl,ex,fp,tg}.c`, each with a nested function and its hoisted twin; harness `probe/T1/probe.sh`, output `probe-row4.txt` (ntvcm outputs of base, flip0, flip1, flip2 all equal and correct).

| probe | flip .MAC vs parent | COM | note |
|---|---|---|---|
| static (`SC_GLOBAL` view, `link_name` diff) | same | 2560 | |
| folded const | same | 2432 | |
| VLA (`vla_size_offset`) | same | 2816 | |
| extern block decl (`is_defined` diff) | **DIFF** | 2304 -> 2432 (+128) | nested now takes the typed long-shift path (3 `iy` lines) = identical to what the parent compiles for the hoisted twin; **PERF-REG shape** on a toy, intrinsic to typed `long << 3`; candidate for the MIR long-shift schedule compensation |
| funcptr | same | 2432 | |
| struct tag (first-mention id) | DIFF | 2560 (same) | |

## Row 5: decisions the guess fed, with function and reader (S2d1 read counts + `T1.flip.reader.*`)

| decision | reader / function | evidence |
|---|---|---|
| shift/add/binary result typing, `deferred_types` | `ast_expr_type_for_sizeof` 17436 reads, `ast_promoted_operand_type`, `ast_fold_binary_target` (support.c 2056), `ast_value_is_long_word_uncached`, `ast_value_is_plain_int_uncached`, `ast_byte_operand`, `ast_cmp_operand_ok`, `ast_low_byte_sum_operand_cond`, `ast_integer_compound_supported`, `ast_update_lvalue_*_type` | p4 shape (below) |
| pointer/array classification | `ast_expr_base_ident_unresolved` 10993, `ast_pointer_expr_type` 3179, `ast_expr_is_array_decay` 3076, `ast_index_*`, `ast_deref_*`, `ast_is_pointer_array_ident`, `ast_member_base_type`, `ast_address_of_value_type`, `ast_struct_addr_expr_supported`, `ast_index_struct_object_type` | |
| sizeof / VLA | `ast_sizeof_whole_vla_sym` 681, `sz_sizeof_value` 405, `sz_sizeof_stack_bounded` 156, `ast_sizeof_expr_value` 120, `sz_deferred_ident_type` | falls to 0 with the flip |
| const-prop / fold | `ast_const_integer_fold`, `ast_const_cmp_extract`, `ast_const_float_value`, `ast_ident_is_const`, `ast_is_direct_long_const_eq_cond` | |
| support / frame ("can MIR lower this") | `ast_validate_symbols_in` 6865, `ident_supported` 4275, `ast_assign_supported_uncached`, `ast_call_arg_*`, `ast_global_byte_array_*`; the scan arena (frame sizing) is itself unflipped | |
| narrowing (`is_narrowed_for_counter`) | `dcc_func.c` narrowing scratch arenas + `sz_ident_is_counter` + `dcc_array_narrow.c` | NOT flippable (residue) |
| LICM / dead incdec | `licm_is_pure_scalar_arith`, `ast_deadincdec_sym_direct`, `ast_divmod_fuse_compound` | |
| `-g` location events | no direct reader; follows the type-dependent scalar-replacement decision | tblkabi / tblkptr below |

## Row 6: S2d1 shapes on the flip (`probe-row6.txt`, `p2h.c`/`p3h.c` twins)

| shape | parent | flip (1 and 2) | result |
|---|---|---|---|
| p2 (`h*31+(unsigned long)k`) | rc 3 | rc 3, same COM; frame -4 B, fewer instructions (167 vs 171 lines) | NEUTRAL/better; flip is closer to the hoisted twin (63 vs 77 differing lines) but not equal |
| p3 (`(b=(unsigned long)933859954UL)<x[3]`, short b) | rc 1 | rc 1; 136 vs 149 lines | better; the hoisted twin compiles WORSE than flip (twin `push iy` path), so "flip == twin" does not hold: nested locals use the slice/scalar-replacement path |
| **p4** (`unsigned << long` in a block) | rc 0, 0xfce0 | **rc 1, miscompile reproduced (0x7fce0 class)** | **SEM-REG**: same latent reader bug S2d1 found. Bisect: restored by `T1_OFF=ast_ident_symbol` alone. The function-scope twin q1 and q2 compile and run correctly on parent and flip. Per the brief this shape STOPS and becomes a reader-repair batch ahead of any flip |
| q1, q2 | fce0 | fce0, same .MAC | |
| `-gline` tblkabi | n/a | +5 lines (`;@dcc-loc` for slice local `v`/`i`) | debug events follow the typed scalar-replacement decision (as S2d1) |
| `-gline` tblkptr | n/a | +77 lines | same class |

## Row 7: oracle tooling (all present and runnable)

- ntvcm of every RG/perf app against `.expected`: `scripts/runall.py` (never `-updatePerfBaseline`); equivalence of changed apps via `ntvcm build/X.COM` and host gcc where portable.
- `scripts/clang-oracle-fuzz.py --gen int|float|frontend --seeds A-B --configs production|modes|all [--off known]`; `--generate SEED file.c` writes one program (used by `census2.py`); generators `scripts/clang_oracle_{gen,float_gen,frontend_gen}.py`.
- `python3 ~/dcc-plan/probe/S2e6/hunt.py N SEED [valid|directed|invalid]` (parent-vs-new .MAC/stdout/stderr/rc, env `HUNT_OLD`/`HUNT_NEW`; its nested-block struct generator needs an int16/int32 width-exact variant for P5).
- `python3 scripts/runall.py -perfBaselineFile probe/T1/perf-flip.csv` (scratch csv), `python3 scripts/perf-vs-ref.py --reference main --current-file probe/T1/perf-flip.csv --threshold 0 --output ...`.
- `python3 ~/dcc-plan/bin/rgsplit.py /home/dave/dcc-wt/t1 /home/dave/dcc-wt/t1-base t1 [--env T1_FLIP=1]` (RG across local/mint/bee); `probe/T1/bisect.py RG.diffs out.tsv` (T1_OFF bisection per differing file); census: `scripts/bind-stats.py --fuzz BLK1 --fuzz BLK2 --compiler dcc --raw ... --output ...` (7 min, 8 jobs) and `probe/T1/census2.py`.
- `T1_FLIP=0|1|2`, `T1_OFF=<comma list of readers | site names by_form,lvalue_rev,reverse,hook_sym | *>`, `DCC_BIND_STATS=1` give the per-cause/per-reader counters (`T1.c.*`, `T1.g.*`, `T1.flip.reader.*`, `T1.would.reader.*`, `T1.view.diff.*`).

## Exact residue that stays on the guess (itemised)

1. Frame scan arena (`ast_scan_for_stmt`): all nested statements built unbound for sizing. NEW, not in the brief.
2. Narrowing scratch arenas (array / scalar / for-counter).
3. Inline-callee arena. 4. Initializer arena (S2e10).
5. Barrier spans anonymous / multi-tag / typedef / `static_assert` (S2e8b); 51-62 char static names (S2e11); field-collision / funcptr / row-pointer (S2e12); non-object records.
6. `peek_simple_unary_type` / `peek_type`; the six uncovered direct readers in row 2.

## Plan for stages 2-6 (after rubber-duck and GO)

- **Stage 2 (scalars)**: add a per-family filter `T1_FAMILY=scalar|ptr|array|struct|float|static|funcptr|row` in the hook so a family flips alone; measure RG diffs per family with `bisect.py`; scalars are what S2d1 touched. First expected finding: p4 SEM-REG; build a repair patch for scratch only to check that nothing else fails behind it.
- **Stages 3-5** as in the brief (pointers/arrays/VLA, structs/unions/floats/volatile/folded const, statics/funcptr/rows).
- **Stage 6** = all on; run P1-P6. Report separately for the bound arena (flip) and attribute the narrowing/scan/inline/init residue via an A/B on `T1_FLIP=2` plus the scan-only unflipped count.
- Open decision for the orchestrator before stages 2-6 are worth running (see message): whether to extend the experiment with a forward-binding mode for the scan and narrowing arenas (bind records computed in a pre-pass; design work) or to accept PARTIAL and run P1-P6 as "bound-arena complete".
- BUG-110 / C1: unchanged; `is_narrowed_for_counter` census is a P3 item. Because narrowing runs in scratch arenas the flip does not change it, so any `mm`-like regression from the flip will NOT come from narrowing; C1 is independent and can run in parallel with T2.
- First compensation candidates already visible: typed long-shift schedule (t1ex +128 B), typed `unsigned long` accumulation (p2).

## Bugs found, not fixed

- None new. p4 / `unsigned << long` in a nested block under the typed path is the S2d1 finding (flip-induced, not a main bug; main compiles q1/p4 correctly), reproduced with `probe/S2d1/p4.c`; it needs a reader repair before any flip family that types shift operands.

## Notes

- Environment: no stray processes; scratch dirs `build/w-t1`, `build/bs-*` removed; `t1-base/build-t1base.log` removed. gdb is unusable here (SVE vector-length error), so reader attribution used counters and `T1_OFF`.
- `A1.hidden_sym` is counted before the hook; the tripwire for flipped idents is `T1.g.*.flipped` (all 0).
