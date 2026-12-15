# S3 design r5b - A* revisited with measurements (supersedes r5 where they differ)

Scratch only: worktree /home/dave/dcc-wt/d-r5 (main d22955a0 + stats tracing, patch `probe/D-r5b/d5b.patch`). Probes, scripts, traces: `/home/dave/dcc-plan/probe/D-r5b/`.

## 10-line summary
1. Q1 identity: POSITION is sound for a function's own tokens. 16 probes (macro, ##, #, include, #define in body, #if, replay) and 2208 census functions: 0 violations. Evidence `q1probes.txt`, `q1census.txt`. Not sound across callee->caller (clones keep no pos/did): needs an explicit remap.
2. Q2 scope: 24+6 one-file probes (q2a.c, q2b.c; dcc under ntvcm vs clang). `[decl_end, scope_end)` reproduces every row except initialiser visibility (needs the walk to include initialisers) and a NEW miscompile family (function-level use before a later same-name local). Evidence `q2a.c`, `q2b.c`.
3. Q3 narrowing: a phase-2 analysis over a bare record table CANNOT reproduce the old decision; five extra data items are needed (section Q3). Keep narrowing as is until a transactional shadow proves it.
4. Q4 scan 2: exact on MAC 803/803 tests, with label AND anon-struct compensation (labels alone: 766/803 under -g). -g/-gline: 16/803 still differ (field owner id). Verdict partial. Evidence `q4.py`, `q4labels.txt`, `q4cmp.txt`.
5. Q4 cost: scans are < 2% of compile time (5 slowest files, `time5.txt`); scan 2 removal is a simplicity win, not a speed win; same for the pre-pass.
6. Q5 state: `ast_bind_begin/end` (dcc_ast_bind_audit.c ~760-860) is already a transactional snapshot of nearly all of it; the pre-pass reuses it.
7. Q6 ranking by risk: incremental < scan-1 producer < A*; by guessed idents removed: 1% < ~14% < ~100% (census below).
8. Found latent miscompile (not to reproduce): inline clone captures caller locals (`p10.c`: clang 34, dcc 44).
9. Recommendation: A*, staged so that scan 2 goes first, shadow before every flip, narrowing flip LAST.
10. Open: shadow of narrowing decisions was not built; first-lex ordering when the pre-pass is the first lexer is argued, not run.

## Q1 Position identity
Mechanism (read, then traced). `replace_source_range` (dcc_preproc.c:1182) splices macro expansions/includes into `src` in place and bumps `g_src_generation`. A splice only happens at the lexer cursor, i.e. at or after every token start already recorded, and `lex_save/lex_restore` (dcc_preproc.c:2302) copy only `g_lex`, not `src`. So once a region has been lexed once, the buffer there never moves again.

Measurements (`D5G` lines, per function, passes -1 inline-record/ident-count, 1 scan1, 2 scan2, 3 real):
- `gen` and `len` are constant from the end of the first lex (pass -2) through the real build in every probe (p08: gen=21 len=504 for passes -2..0; p02 gen 11 len 374; p13 gen 3 len 289). The first lex happens in `record_inline_function_if_simple`/`scan_function_body_ident_counts`, before scan 1; at pass -1 `gen` is still lower (p02 7->11, p08 12->21). So a pre-pass that lexes first would itself be the splicing pass; positions it records are post-splice only if it records them as it goes (true: it records `tok_start_pos` at the declarator, which is already past the splice).
- macro-expanded declarators get the expansion start offset, unique per expansion site (p14: macro-block repeated 5x gives pos 179, 211, 251, 272, 326; p03 `##` paste pos 162/184/244; p06 header body declarators pos 204/259 in the spliced buffer).
- `q1.py` checks per function: one spelling per position; declarator positions unique; gen constant from pass 1; declarator sets equal across scan1/scan2/real; ident names agree between arenas; no position shared by two functions. Probes 16/16 and census 2208 functions (33611 real idents, 16964 seen in scan): 0 violations.
- `__COUNTER__` is unsupported (pre-existing). `__func__`, `__LINE__` fine. Static declarators have no position key today (they trace pos=0): the pre-pass must add it.
- Where position is NOT enough: (a) inline clones (dcc_ast_capture.c:~450, dcc_mir.c:~2027) copy `type/sval/sym` but not `pos/decl_id/file`, and callee idents carry callee-source positions with `did=0`; (b) decl ids are freed at `ast_bind_function_begin` (dcc_stmt.c:44); (c) bound declarator SETS differ between bind and replay at dead-code/barrier edges, so an ordinal-in-token-order key is fragile: it shifts when a barrier span is skipped. (d) tag index drifts +256 per pass for anonymous local structs (26 declarators): types must not be keyed by tag index.
- Existing production precedent: `add_struct_def` (dcc_types.c:520) already de-duplicates local struct definitions by `(g_src_generation, tok_start_pos)`; position+generation identity is already in use.

Verdict: key = `(g_src_generation, tok_start_pos)` of the declarator name token, per function, stored on the record. Alternative not needed. Clones: callee gets its own pre-pass records (callee body is a function); the clone carries an explicit map callee-record -> {caller temp | callee-global Sym}, never position lookup.

LATENT MISCOMPILE (log, do not reproduce): `p10.c`, `static inline int addg(int x){return x + a;}` with global `a` and a caller local `int a = 10;`: clang exit 34, dcc exit 44 (ntvcm). The clone's `a` is re-resolved by name in the caller's scope. This is exactly the guess class the architecture removes.

Unsure: (1) first-lex order when the pre-pass is the first to lex a body (argued by the monotonic splice argument, never run); (2) `#if` state differing between passes (only p13).

## Q2 Scope boundaries
Rows verified with `q2a.c` (r01-r24) and `q2b.c` (b1-b6); clang oracle, dcc run under ntvcm (`o/q2/`). Differences: r05 is a platform difference (int is 2 bytes); r21, b2, b4, b6 are dcc bugs.

| Row | C rule (clang agrees) | dcc today | Range `[decl_end, scope_end)` ok? |
|---|---|---|---|
| `int d = sizeof(d)` | d visible after declarator, in own init | correct (r01), but the init ident is built in the init arena, `sym=1 did=0` (unbound) | yes, if the walk includes the initialiser; current binder skips initialisers |
| `char a[sizeof(a)]` | bound sees OUTER a | correct (r02) | yes: decl_end is after the whole declarator including `]` |
| `int x = (x=5, x+1)` | x visible | correct (r03), init arena, unbound | yes (needs initialiser walk) |
| for-init `for (int i..)` | scope = the for statement | correct (r04), did=1 | yes, scope_end = end of the for body |
| `for (int i = sizeof(i)..)` | own init sees inner i | correct (r05) | yes |
| `for (int i=1, j=i+1;..)` | j init sees i | correct (r22) | yes |
| `switch{ int q; case..}` | q scope = switch body | correct (r06) | yes |
| label vs variable `L` | separate namespace | correct (r07) | yes (labels separate table) |
| `enum{A=1,B=A+1}` | A visible after its enumerator | correct (r08) | yes |
| `enum{K=K+1}` (outer K) | init sees OUTER K, then inner K | correct (r09) | yes: visible after the enumerator's init |
| block enum shadows file enum | inner wins | correct (r10) | yes |
| inner block end | outer visible again | correct (r11, r18, r24) | yes |
| use before later nested-block decl | outer name | correct (r12, b3) | yes |
| member `.n` vs local `n` | members are not ordinary idents | correct (r13) | n/a (member scope) |
| tag `struct d` vs var `d` | separate namespaces | correct (r14) | n/a (tag table) |
| static local + nested shadow | shadow ends with block | correct (r15, r16) | yes, statics need a position key |
| variable named like a typedef | variable wins in its scope | correct (r17) | yes |
| parameter shadowed in nested block | inner | correct (r19) | yes |
| block `extern int gd` | refers to file-scope gd | correct (r20) | yes |
| FUNCTION-LEVEL use before a later same-name local (global/outer) | outer/global during the use | WRONG: b2, b4, b6, r21 read the later local (0/garbage) | yes: range model gives the correct answer; BUG, log it |
| K&R params | not probed (dcc accepts; needs its own probe) | OPEN | params: scope = function body, decl_end = declaration `;` |

Observation on the bug (b2/b4/b6): the real-build AST nodes for both `gd` uses carry the same `sym` (`D5I fn=b2`); the distinction is lost at MIR lowering, which re-resolves by name when function-level locals are live. Nested-block case b3 passes because `ast_block_decls` hides. So the by-name path (MIR M-repairs / `hidden_sym`) is the cause; a bound record per use fixes it. It is a correctness bug fixed BY the migration, so it must be a deliberate output-changing batch, never silently inside an identity batch.

What the current binder (`ast_bind_lookup_ident`, `ast_decl_span_bind`) does not cover: initialisers (skipped lexically, so init-arena idents are unbound: r01, r03, r05, r12), function-level locals (live `locals[]`, did=0), statics, enumerators, parameters. A table that serves every arena must therefore be produced by a walk that includes initialisers and all declaration kinds; the existing binder is NOT an oracle for them.

## Q3 Narrowing: what must be shadowed
Three analyses, all in dcc_func.c: array (try_narrow_local_int_array 2736), scalar (try_narrow_register_scalar 2834), for-counter (try_narrow_for_counter 2883). Common driver `narrow_build_speculative_scope` (2552) = skip the rest of the CURRENT declaration lexically, then loop {`}`/EOF -> return; `starts_type() && !typedef` -> `narrow_skip_declaration_statement` (returns 0 and aborts on any top-level `=`); else `ast_build_stmt`}. Any NULL aborts the whole decision to "not narrow".

Inputs read: `name`, declared `type` (must be plain `int`, no pointer, not struct), `arrlen/total_elems`, `g_last_array_dim_count`, `g_lex.tok.kind == '='` (a declarator WITH initialiser never narrows: early return 0), `is_register` (scalar), `opt_no_narrow`, `(type & TYPE_UNSIGNED)` (for-counter), the token stream to the block's `}`.
Analysis helpers (dcc_array_narrow.c) are NAME-based: idents compared by `sval` (`strcmp` at 49/108/309/..); no symbol identity. Shadowing inside the scope is conflated by name today.
Outside reads: `find_local(deps[j])` and `->has_init`/`->storage` (dcc_array_narrow.c:1049-1056) = the live local table AT THE SITE (what is declared and not pruned so far, with `has_init`), `find_global`, `narrow_dep_is_unsigned_byte(sym)` for params/globals (type of the symbol).
Idents inside the scratch parse resolve against live `locals[]` + guessed/default-int for later declarations skipped lexically (their type is never seen; `int` is assumed, dcc_ast_build.c:190).
State written/left behind: all restored by `spec_parse_save/restore` (2644/2684) except (a) `g_decl` beyond the three volatile fields, INTENTIONALLY left clobbered (comment at 2592: restoring it makes the second declarator of `register int i, j;` narrow, BUG-110, perf regression on tests/mm.c); (b) scratch arena contents (reset each call); (c) `asm_suppress_depth` bracket (balanced); (d) `g_diag_error_count` bumps even when suppressed (dcc_diag_emit.c:497). Struct/anon tables can grow (tag drift above).
Abort conditions: `NULL` from the driver (typedef, unsupported statement, initialised later declaration, no `}`), failed byte-safety proof, a dependency that is a later-initialised local, a dependency that resolves to a param/global that is not an unsigned byte.

Can a phase-2 analysis over a bare pre-pass table reproduce every decision? NO, unless the table/analysis carries:
1. **Per-record `has_init` and "declared before the site" visibility** at the site, plus the prune flag (`decl_prune_unreferenced_local` removes locals, so `find_local` can miss a declared-then-pruned name): the dependency check must replay `find_local` = {scope-visible at site AND not pruned AND declared at-or-before site}.
2. **The "later declarations default to int" quirk.** Today a later-declared name is typed `int` in the scratch build; with true bound types an ident of type `unsigned char`/`long`/pointer changes folding, promotion, and escape decisions. This is the one place where truer data can change output. The flip must either reproduce default-int for later declarations (a shadow flag "declared after site") or be a deliberate output-changing batch.
3. **Name-based conflation**: the analysis matches by spelling, so a nested-block shadow with the same spelling is treated as the same variable (conservative or not depends on the case). Keep name matching in the first version; moving to record identity is a later, separately-shadowed change.
4. **The `register int i, j` partial `g_decl` clobber**: it is a state side effect on LATER declarators, not a decision input; the phase-2 version has no probes, so the clobber disappears and `j` would narrow (BUG-110). Must be reproduced explicitly (a per-declaration "previous declarator in this statement was probed" bit) or accepted as an output-changing batch with perf row sign-off.
5. **Skip-vs-parse equality**: later declarations are skipped lexically, so identifiers in their initialisers are never seen (abort on `=`). A phase-2 walk over the bound AST sees them; to stay identical it must abort on the same condition (initialised later declaration => not narrow).
Everything else (arena, lexer cursor, counters) is a snapshot already.

Shadow method (not built, listed as batch S3p5): at each narrowing site run the OLD probe and the NEW analysis (record table + bound walk) side by side, compare the 3 results plus the dependency sets; the decision remains the old one; counter by cause. Zero mismatches over the 803 tests + RG gives the license to flip. Narrowing builds run 3x per site (scan1, scan2, real), 7x for 41 nested sites (r5), so the old decision is already evaluated repeatedly; with scan 2 gone, 2x.

## Q4 Scan 2
(a) History. Initial commit b85d1433 already has two `scan_function_body()` calls (first records `current_local_bytes = local_size`, then restores `nlocals/local_size/param_offset`; second re-scans and does NOT restore `nlocals`, so in the first design it left `locals[]` populated for `gen_compound`). Later commits only patched around it: f73992332 (asm_suppress_depth), e4d20dfb0 (`nenum_consts` restore), 52fecbda 2026-07-01 (`nulabels = saved_nulabels` before scan 2), b567eca14 (`opt_stack_check`), 73ecae3c (lex_save). Today the state after scan 2 is reset again before the real build (dcc_func.c ~3740-3790), so scan 2's only surviving effects are counters. No commit records a rationale for scan 2 itself. Frame size: `scan1 == scan2` for 2217/2217 functions (`D5F`).
(b) Differences in the 3/307 files (`tboolopt`, `tfuzzcl3`, `tgotocap`): label numbers only (0 differing lines after normalising `L<n>`); COM bytes were not compared (an identical MAC modulo label spelling assembles to identical bytes; not run). With `-g`, additional files differ for a second reason, tag index and `__anon_N` numbering (below).
(c) What scan 2 consumes: labels (`new_label`, dcc_diag_emit.c:621) in 9 of 3020 functions (400 test files, `q4labels.txt`), and in EVERY function scan 1 and scan 2 allocate the same number (0 mismatches). Anonymous struct definitions: `add_struct_def` de-duplicates only NAMED local structs (by position), so each scan adds new `__anon_N` entries in `struct_defs` and `field_defs`, and `g_anon_struct_counter` advances.
(d) Experiment (scratch patch, env `DCC_D5_NS2/NS2L/NS2T`): skip scan 2; advance `label_id` by scan 1's consumption; replay scan 1's anonymous struct/field entries under fresh `__anon_N` names.
- plain MAC, 803 test files: **803/803 byte-identical** (stdout/stderr/rc equal too) with label compensation alone and with both.
- `-g`: label-only 766/803; with anon compensation 787/803; `-gline`: 782/803 then similar. The remaining 16 differ in `;@dcc-field <owner-id>` lines (owner index 2 vs 1, `tblfcons`): owner struct ids are derived from table position, which my copy does not reproduce. This is a debug-metadata-only difference tied to anonymous structs.
- A blind copy of ALL struct entries (including named) breaks compilation (21 files, rc 1), so compensation must be anon-only or, better, replaced by a fix: make anonymous local structs position-keyed like named ones (their tag index and `__anon_N` then stop drifting). That is output-changing only for `-g` metadata numbering and is the right design.
- Timing (`time5.txt`, 3 runs x 5 slowest files): base vs no-scan2 vs `-fno-narrow` differ by < 2% (noise). Scans are not a performance problem.
Verdict: scan-2-removable-exact = PARTIAL. Exact for the generated MAC (803/803); exact for everything incl. `-g` needs the anon-struct identity fix. Full 997-file RG was NOT run: the box was busy (heavy gates and fuzz running, `ps`), the requested condition was "idle".

## Q5 Pre-pass state and cost
A bound statement walk with narrowing off touches the same mutable state as the real build. Already snapshotted and restored by `ast_bind_begin/end` (dcc_ast_bind_audit.c ~700-860): `g_decl`, `g_func_pass` (for_seq/for_decl_seq/scope_depth/block_seq/static_local_seq/compound_literal_seq/licm_seq), `nulabels`, `errors`, `g_diag_error_count`, `asm_suppress_depth`, token suffix flags, `g_ptr_array_*`, VLA bound, `g_anon_struct_counter`, typedef parse state, proto globals, `g_frame`, `nstruct_defs`, `nfield_defs`, and the "residue" audit of `ntypedefs`, `nenum_consts`, `nglobals`, `ndefs`, `nstrings`, `nused_extrns`, `label_id`, funcptr protos.
Not covered, must be added to the pre-pass transaction or proven idle: (1) `opt_stack_check` (any lexing past a body processes `#pragma stack_check`; dcc_func.c 3686 comment), (2) `process_compound` binding-record reset at dcc_stmt.c:44 (the pre-pass table must live in its own per-function store, not in `AstBoundDecl`), (3) the identifier census, which runs before the scans (so the pre-pass must run after it or not feed it), (4) `ulabel_ids/nulabels` (labels defined in the body), (5) the string/static pool (`nstrings`, local statics: `static_local_seq`), (6) inline recording side tables, (7) `hidden_sym` table (to be deleted, not snapshotted), (8) deferred-type tables, (9) `g_src_generation` (monotonic, must not be rolled back).
Diagnostics: errors raised inside a suppressed walk still bump `g_diag_error_count` (dcc_diag_emit.c:497); the pre-pass restores it, so a diagnostic seen only in the pre-pass must be re-emitted by the real build exactly once (counter shadow: error counts equal before/after).
Cost: scan work is under 2% of compile time on tcapblk, tbigfunc, fint, cint, tptrrhs (`time5.txt`: 2.02/1.33/0.98/0.88/0.73 s; skipping a whole scan or narrowing changes nothing measurable). A pre-pass of the same order is acceptable; no performance gate is needed for it.

## Q6 Routes ranked, batches
Census (r5, 307 files, 2217 functions): guessed-unbound DISTINCT idents 9321 = real 71, narr_f 5619, inline 4684, scan 1316, narr_a 340, narr_s 41, init 22 (arenas overlap; same token appears in several).

| Route | Idents it removes | Risk | Why |
|---|---|---|---|
| incremental convergence (real + init arenas only) | real+init ~93 (~1%) | lowest | cannot reach scans/narrowing/inline; T1 already showed 9% of read events |
| scan-1 producer (record from the first scan, narrowing delayed) | scan 1316 + real 71 + init 22 (~15%) | medium | scan 1 is not bound, has barriers/dead-code edges, runs before the census; narrowing (6000) and inline (4684) stay |
| A* (separate bound pre-pass keyed by position, transactional, then consumers flip) | all arenas incl. narrowing and inline callees (~100%) | highest | new producer + new invariants; but every flip is shadow-proven and reversible |
Ranking by risk: incremental < scan-1 producer < A*; by coverage the reverse. Only A* can ever delete the guess; the other two are partial stopovers. Recommended: A*, with the cheap neutral wins taken first.

Revised batches (all keep both scans until S3p3; every flip preceded by a shadow):
- S3p1 (pure identity, shadow only). Add the per-function record table `{gen,pos,name,kind,decl_end,scope_end,type,storage,flags,has_init}` produced by a standalone walk over the body (initialisers, statics, params, enums included), narrowing OFF, inside the `ast_bind_begin/end` transaction + `opt_stack_check` + census ordering. Nothing reads it. Shadow: counters comparing scan1/scan2/real declarator sets by position, spellings, types (r5 found only tag-index/const-fold/barrier mismatches), plus scope range vs `q2a/q2b` rows. Size ~500 LOC. Stops it: any record mismatch not in the known cause list, or any output byte change.
- S3p2 (pure identity). Consumer-free scope proof: assert range lookup == live `find_local`/binder result at every ident build in the real arena and in scan 1 (counters only); include the use-before-later-local bug as a known, counted mismatch. Stops it: unexplained disagreement.
- S3p3 (identity for MAC, scratch-proven). Remove scan 2 with label compensation (`label_id += scan1`), and anon struct identity: either compensation or position-keyed anon structs (the latter changes only `-g` numbering: split into S3p3a MAC-identical, S3p3b `-g`-metadata change with a baseline refresh). Proof: 803/803 + full RG (not yet run), `-g/-gline` diff limited to anon ids. Deletes one scan call and the second reset block. ~60 LOC.
- S3p4 (identity). Clone remap: carry `pos/gen/decl` for callee idents, store callee records, explicit callee-to-caller map in `clone_inline_expr` and `mir_clone_inline_expr`; shadow-compare against the name path. Does NOT fix the p10 miscompile yet.
- S3p5 (identity, shadow). Narrowing shadow: per site run OLD probe and NEW analysis, compare decision + dependency set (inputs 1-5 above). Decision stays old. Stops it: any mismatch not explained by default-int typing; each needs an explicit rule or an output-changing sign-off.
- S3p6 (output-neutral flip). Consumers read the table, guess kept as fallback with a counter that must stay 0: initializer arena + real arena first (the 6 direct readers: dcc_ast_capture.c:288, dcc_ast_sizeof.c:275/:912, dcc_mir.c:1963/2063, dcc_array_narrow.c:1049 take a record/node identity instead of `find_sym`), then scan 1, then inline callees (clone map), then prototype arena and `peek_*` token peeks.
- S3p7 (output-changing, deliberate). Fix use-before-later-local (b2/b4/b6/r21) and the inline-capture miscompile (p10); add regression tests; narrowing flip with default-int replaced by true types or a rule (separate perf sign-off for mm.c `register int i, j`).
- S3p8 (deletion). Delete `deferred_types`/`ast_types_deferred`/`sz_deferred_ident_type`, `hidden_sym` (replaced by record identity on nodes), MIR repairs M1..M11, `ast_block_decls`/`DeclBinding`, `decl_resolve_declarator`'s look-aheads. Allowed only when the guess counter is 0 for EVERY arena (including init and inline clones) over tests + RG.
Order constraints: S3p1 -> S3p2 -> {S3p3, S3p4, S3p5 in any order} -> S3p6 -> S3p7 -> S3p8. S3p3 does not depend on the table and could even go first.

## Declared vs storage type
Record carries `declared_type` (what the C source says: `int`; used by sizeof, promotions, folding, -g) and `storage_type` (what the optimiser chose: `unsigned char` after narrowing, `narrow_kind` 1/2/3, dcc_declarator.c ~424). The pre-pass records only `declared_type` (narrowing OFF). Narrowing later fills `storage_type` after the declaration analysis; nodes carry the declared type; MIR/emitters read storage through the record. Do not let the view layer fill `n->type` from storage: that is the BUG class T1-rd flagged.

## Interaction with S2e residue and S4a
- S2e8b (anonymous/multi-tag/typedef/static_assert barrier spans): becomes easier; the pre-pass walks them natively (no barrier), but the walk must allocate no struct slots; fix anon identity (S3p3b) first.
- S2e10 (initializer-built idents): obsolete once the walk includes initialisers (S3p1/S3p6).
- S2e11 (51-62-char statics): easier; position key replaces name-length-limited tokens.
- S2e12 (funcptr/row/field collision): becomes the record's `kind` + scope; no new work beyond S3p1.
- S4a (token table deletion): only after S3p6; the pre-pass is the replacement of `ast_block_decls`/`DeclBinding`, so T8 is S3p8.
Must come first: S3p3b (anon identity), then S3p1.

## Open
- Narrowing shadow (S3p5) not prototyped; the five data items come from reading plus the census of guessed idents in narrowing arenas (6000 distinct), not from a shadow run.
- COM bytes of the 3 label files, the full 997-file RG for scan-2 removal, K&R parameter scope, first-lex-order with the pre-pass as first lexer.
- Whether b2/b4/b6 are a MIR re-resolution (observed) or an AST-build quirk (not isolated).
