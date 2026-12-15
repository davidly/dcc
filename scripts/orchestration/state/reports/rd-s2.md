# rd-s2: design review of S2 against live code (daeb5b95), verdict GO WITH CHANGES

Read-only review; evidence is file:line on daeb5b95. Line numbers drift, grep the names.

## Core finding
S2 cannot be a plain `DeclMode BIND` flag on `decl_resolve_declarator`. Resolve reads and writes live replay state, and narrowing reads the live symbol table, so the decision gate fails unless S2 projects earlier bound declarators into the table.

## 1. BIND disturbs live state
- `enum DeclMode` (dcc.h ~1030) has only SCAN and CAPTURE; the non-capturing branch emits the redefinition error when `!scan_mode`; BIND needs its own branch.
- Writes a BIND call would disturb:
  - `enter_for_decl_rename` calls `fatal("for-init scope mismatch")` when `for_decl_recording` is 0 and pushes the rename stack (dcc_symbols.c ~177); `enter_block_decl_rename` / `enter_static_local_rename` bump `block_scope_rename_counts[depth]` (shared) and push the rename stack (dcc_symbols.c ~196-217); nothing pops them at build time.
  - `static_local_seq++` (dcc_declarator.c ~373).
  - `try_const_fold_local` -> `add_local_known` does `nlocals++` and sets `g_ident_counts[].declared`, never rolled back (dcc_symbols.c ~679, dcc_func.c ~1148).
  - `declare_block_function` writes globals.
  - Parser globals: `g_last_array_*`, `g_ptr_array_*`, `g_funcptr_*`, `current_field_array_elem_size`, `g_vla_pending`, `g_vla_dim_*`; lexer position.
- Live reads that are wrong at build time: `find_local_decl`/`scope_depth` read `locals[]` (nested-block locals only enter at replay); `for_decl_seq` is -1; const-fold `sizeof(name)` uses `find_sym`.
- Fine at bind time: `local_name_address_taken_ahead`, `local_name_used_ahead` (lexical from the current token).
- `ast_build_stmt` also runs outside the function pass (dcc_func.c ~660/~866 pre-build inline bodies; `ast_scan_for_stmt` in dcc_ast_stmt_meta.c ~208), so BIND needs an explicit enable flag set only by `ast_process_statement` and the dead-code build.

## 2. Counter mirror
- The build does NOT consume `block_seq` / `for_seq`: `enter_scope` (dcc_symbols.c ~275) and `walk_for` (dcc_ast_metadata.c ~298) plus the gate probe do. `ast_process_statement` saves/restores them (dcc_ast_stmt_meta.c ~543). The mirror needs its own counters seeded from the live values at each outermost `ast_build_stmt`.
- `AST_SWITCH` calls `enter_scope()` (dcc_ast_metadata.c ~455) in addition to its body compound (extra `block_seq` id and depth). `AST_FOR` pushes no scope but takes a `for_seq` even without a declaration; for-init names land in the enclosing block's table.
- goto/labels do not touch the counters. A dead statement with no re-entry label is built but never replayed (dcc_stmt.c ~84-110); builds on a failure path return NULL partway and the switch/for builders do not unwind, so the scope stack must be reset at the root.
- `ast_capture_struct_value_element` trial parse is an expression build and never reaches a statement builder (delete it from the plan's speculative list).

## 3. Audit and the three decisions
- Narrowing reads the live table: speculative build resolves identifiers against live `locals[]` and the rename stack (dcc_func.c ~2530-2566); `narrow_*_is_byte_safe` calls `find_local` then `find_global` (dcc_array_narrow.c ~1049-1060). Example: an earlier same-block local shadowing a global `int x` is found at replay but missing at bind time, so narrowing is declined.
- Const-fold reads `sizeof(name)` through the live table.
- Prune is lexical and reproduces at bind time, but it also runs after the initializer (`decl_prune_unreferenced_local`, dcc_declarator.c ~534); `LocalDeclResult` has no `pruned` field.
- A nested `try_narrow_*` resets static scratch arenas (dcc_func.c ~2662, 2758, 2803) while the outer speculative AST is alive: BIND inside a speculative build is a use-after-reset, so BIND must be disabled there.
- `decl_install_local` has no AST node and runs up to three times per declarator (scan pass, gate probe, real replay); statics go through `decl_install_static`. Compare only at the real replay (`CAPTURE && !scan_mode`) using a record cursor set by `ast_replay_decl_span`.

## 4. Split
- **S2a** parameterize resolve: add a lookup/rename/const-fold environment, add `pruned` and `const_value` to `LocalDeclResult`, extract the block and static name formatters, extend `SpecParseState` with the parser globals S1 listed plus `static_local_seq`. Gate: RG identical.
- **S2b** counter mirror: the build scope stack with switch/compound/for pushes, plus a names-only audit of internal names against `enter_*_rename`. No BIND. Independent of S2a apart from the name helpers.
- **S2c** BIND + audit: depends on S2a and S2b. Decision gate.
- Independent of all: the `SpecParseState` extension and removal of the redundant prototype at dcc_expr.c ~954 (dcc.h ~1176 already declares it).

## 5. Plan text that is stale
- `DeclMode BIND` -> add `DECL_MODE_BIND` to `enum DeclMode` with its own branch.
- "block_seq and for-seq are consumed in source order by build" -> false (see 2).
- "share the name formatting helpers" -> none exist except `make_for_rename_name` (dcc_symbols.c ~132); block/static formats are inline (~197, ~215): extract them.
- "block, for and switch-body nesting" -> switch takes its own scope id, for takes none.
- `DeclSpan` is at dcc_ast_build.c ~2026, `bind_tags` ~2554, bind call sites ~1908 and ~2745, the bindings list is prepended (reverse order, ~2154).
- "merge the two walks" -> `ast_decl_span_seek` (~2429) refuses `unsupported_for_storage` spans (static, extern, typedef); `ast_decl_span_bind_functions` uses `seek_any`. A merged walk must use `seek_any` and cover static and extern declarators.
- "speculative builds" = `try_narrow_*`, the inline body pre-builds, the dead-code build, `ast_scan_for_stmt`.
- "save/restore the bind scope stack depth with SpecParseState" -> disable BIND while building speculatively instead.

## Amendments for the worker briefs
1. Three commits/workers: S2a, S2b (parallel), then S2c.
2. BIND runs only when an enable flag is set (generate-pass `ast_process_statement` and the dead-code build); off in speculative, inline-body and scan builds.
3. BIND wraps the call in `asm_suppress_depth++` and snapshots/restores all parser globals and the lexer.
4. BIND uses no live rename, find or `add_local_known` calls; resolve takes an environment instead.
5. S2c projects earlier bound declarators into `locals[]` and the rename stack for the duration of narrowing and const-fold, with no `note_local_name_declared`. If that cannot match, STOP and report the failing shapes (decision gate, plan section 3).
6. The audit compares at the real replay only, with a record cursor; it covers statics and `pruned`.
