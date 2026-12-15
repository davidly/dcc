# S3 design: ordered batches after S2c2b (main 1dacee45)

Delivered: bound records for every nested-block/for-init span (S2c1; 56/4061 spans unbound = tag-defining, typedef, static_assert, seek failures), persistent `decl_id` + publish-by-id (S2c2a), `AstNode.decl_id` + MIR `#d` + id pass for ONE slice (S2c2b). Still guess machinery: `n->sym`/`hidden_sym`, `deferred_types`, `ast_ident_symbol`, token `DeclBinding` table (`ast_block_decls`), M1..M11. The plan's S3a assumed every local bound at build; only the slice is. So S3a is split into per-family coverage steps (S2d*) before any deletion. Rule for every step: identity (only object-eligible kinds need MIR `#d`; for the rest `object==-1` and the only name-keyed consumer is M2 retype) plus bound TYPE, RG-identical, tripwire counter -> 0.

## (a) Kinds still unbound / name-keyed

| Kind | Resolved today by | Binding that replaces it | Risk | Closes |
|---|---|---|---|---|
| Slice int scalars (type only) | hidden_sym NULL -> TYPE_INT (A5) -> deferred (A2) -> M2 retype | `ast_ident_symbol` reads record view (S2d1) | med: narrowed type seen before install | A1/A2/A5 start |
| For-init int scalars | M1 loop-exit range heuristic (A11), name-keyed | decl_id + `#d`, for_init records | med | A11, GL4 part |
| Pointers (member/deref/index bases, ptr arith) | `ast_unique_field_by_name` (A13), M4/M5/M7, name lookups | bound type on ident; member node carries base type | HIGH: struct-id of first-mention tags not final | GL2, A13, M4, M5 |
| Arrays / VLAs | token `is_array` `[` scan (A3), `#vlasz` names, M3/M5 | record `is_array/vla`, bound dims | HIGH | GL3/GD1, M3, M5 |
| Structs/unions | `hidden_sym`, B8 struct-value paths, field-by-name | bound struct type | high | GL2/GL7 |
| Floats, volatile, const-folded | A4 by-form tests on live syms, name-keyed MIR | bound flags (fold/prune already reproducible) | low-med | A4 |
| Funcptrs, block fn declarations | `ast_indirect_call_proto_sym` live lookup (A12), callee name copy | bound declarator type, callee `decl_id` | high | GL1 |
| Block statics | backing name `name#N`, `static_local_seq`, M1/M2 by name | decl_id + publish backing name | med-high | GL4 (f78/f92) |
| Function params, file-scope globals/functions | live Sym at build (stable); only wrongly hidden by pending decl | bound only when hidden: nothing new beyond `n->sym` flip | low | with S3a |
| Enumerators (file/block) | `find_enum_const`, A10 token shadow test | bound scope decides | med (latent enumerator bug must stay) | GL5 |
| Idents in initializers | built at replay with live syms (`ast_bind_building` false) | bound build for initializer arena | med | A1 residue |
| Inline-callee idents | pre-built unbound in `g_ast_inline_arena`, name keyed | bind callee body once per expansion | HIGH | A1, M1 residue |
| sizeof/index/member bases, callee name | raw `sval` copies dcc_mir.c ~2601, 3167, 4570/4584, 4707, 5283 | `#d` at those sites (object kinds) | med | M1/M2 |
| Barrier spans (tag-defining, typedef, static_assert) | token `DeclBinding`, `ast_decl_span_declares_name` | records for these spans (tables mutate: BUG-181 area) | HIGH | A3, A10 |
| goto labels | label name table, not an ident | out of scope | - | - |

## (b) Order, deletions, parallelism

1. **S2d1** slice type: `ast_ident_symbol` reads view for `decl_id`; deferral cleared for bound idents; shadow census first. Deletes nothing. Needs `dcc_ast_build.c`, `dcc_ast_classify.c`, `dcc_ast_sizeof.c`, `dcc_ast_bind_audit.c`. Serial (everything after depends on its verdict).
2. **S2d2** for-init int scalars: identity + type. Enables nothing alone; needed for S4a. Files bind_audit, ast_build, dcc_mir. Serial after S2d1.
3. **S2d3a..d** types only, one family per batch: pointers; arrays/VLAs; structs/unions; floats/volatile/const. (d independent; a-c each touch the same readers: serial.) Can run parallel with S2d2 only if worktrees merge serially and S2d2 avoids classify.c.
4. **S2d4** statics (identity + backing name), **S2d5** barrier spans bound (tag/typedef/static_assert), **S2d6** function-pointer/block function declarations + callee `decl_id` (GL1), **S2d7** `#d` at the remaining raw-name MIR sites (callee, member, sizeof/index base, `MIR_STORE_INDIRECT`). S2d5 touches decl-span build only: parallel with S2d4/S2d7 (merge-serialised). S2d6 after S2d3a.
5. **S2d8** initializer idents (bound replay-time build) and **S2d9** inline-callee idents (bind once per expansion). Last: highest risk; may stay BLOCKED and then limit S3a to a defined residue.
6. **S3a** (after S2d1..S2d9; tripwires `A5.ident_type_int`, `A2.*`, `A1.*` = 0 except genuine undeclared): `n->sym` = bound view; delete `hidden_sym` (dcc_ast.h:132, dcc_ast.c init, dcc_ast_build.c TOK_ID, MIR 1635/1671/2706 branches), `deferred_types` + `ast_types_deferred` + `ast_expr_base_ident_unresolved`, `ast_ident_symbol`, `sz_deferred_ident_type`, MIR deferred consumers (3288..5152). Intended diagnostic change GL9. Serial, touches all five files.
7. **S3b**: delete token table `ast_block_decls`/`AST_BLOCK_DECL_MAX`/`DeclBinding`, `ast_decl_span_declares_name`, `ast_integer_by_form` family, A9/A10 shadow tests; fixes GL3, GL5. Needs S2d5. **S3c**: `ast_indirect_call_proto_sym` -> `n->a->sym` (GL1), `ast_unique_field_by_name` (GL2, A13), A7 peek. S3b and S3c are parallel-safe (different functions) but both edit `dcc_ast_build.c`: merge serially.
8. **S4a** delete M1 + `mir_rewrite_aliases` + `S2c2.id_m1_agree` block once `M1.alias_rewrite == 0` after the id pass (S2d2, S2d4, S2d7 done); GL4. **S4b..S4g** (M2..M10 repairs, each when its `M2.retype_*`/`M3`/`M4`/`M5`/`M6`/`M7` counter is 0 post-S3a) are independent but all edit the `mir_resolve_deferred_metadata` region: serial merges, runnable concurrently in worktrees. **S5a..d** (pure gate, P1-P3, P8, M11 deleted, `find_sym` -> `n->sym`) after S3 (+S4a for P3); S5b/S5c are independent per file. **S7** promote GL repros; **S8** final audit.

## (c) Risk ranking (high to low) and BLOCKED forecast

1. S2d9 inline-callee idents, S2d5 barrier spans, S3a deletion batch: likely BLOCKED or reduced to a residue. Rubber-duck review first for all three (tag tables mutate during bind; the inline arena is built before the caller's records exist).
2. S2d3a pointers/member bases (A13: first-mention tag struct ids not final), S2d3b arrays/VLAs (`#vlasz`), S2d6 funcptrs: BLOCKED plausible; review S2d3a design first.
3. S2d4 statics (backing name, `static_local_seq`), S2d8 initializers: medium; S4a (M1 deletion needs exact coverage).
4. S2d1, S2d2, S2d3c/d, S2d7, S3b, S3c, S4b-g, S5b/c: low-medium; S2d1 is the crux hypothesis check (type from record, narrowing reproducible). A BLOCKED S2d1 means the S3 order must be redesigned (type binding needs an extra mechanism) and nothing after it should start.
Pre-existing items to re-check after S3a/S3b: `ast_decl_span_declares_name` SEGV via `sz_noted_decls`, the env-only audit false-fatal (switch-body local after `sizeof` of its outer namesake), block-local identifiers >= 32 chars rejected on both.

## (d) S6 (replay adopts bindings)

Not recommended. After S3/S4/S5 the replay's remaining jobs are frame allocation, initializer capture, VLA allocation and debug events; adopting bindings there changes names/offsets/counters (the very output we hold byte-identical), has the highest runtime risk, and its payoff is only removing a second derivation that, after S4a, nothing consumes. Schedule only if `DCC_BIND_STATS` after S5 shows replay re-derivation still causing a gap, with an explicit go/no-go.
