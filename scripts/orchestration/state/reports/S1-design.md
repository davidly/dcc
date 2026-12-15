# S1 design: one local-declarator front end (refactor, no output change)

## Live shape (b402defe)
Bodies: `parse_local_decl_after_type` (dcc_decl.c; legacy "EMIT" body), `scan_local_decl_after_type`
(dcc_func.c; "SCAN" body), `scan_static_local_decl_after_type` (dcc_func.c; one body used by every mode).
Contexts: top-level scan (`scan_function_body`, SCAN body, scan_mode=0), nested scan (`ast_scan_decl_span`,
SCAN body, scan_mode=1), emit (`process_compound`, `ast_replay_decl_span` via `replay_declaration`, EMIT body,
scan_mode=0) and classify probe (`ast_replay_decl_span` with scan_mode=1 and MIR active, EMIT body, then
`mir_neutralize_decl_probe_since`). `ast_decl_span_bind_functions` is a separate walker; left alone.
The drivers stay as the three entry points (callers unchanged) but become thin loops:
`resolve; install; initializer handling; prune`. Declarator logic lives once in new `dcc_declarator.c`.

## API (dcc.h)
- `enum DeclMode {DECL_MODE_SCAN, DECL_MODE_EMIT, DECL_MODE_PROBE}`. PROBE = EMIT body with scan_mode=1
  (`scan_mode ? PROBE : EMIT` in the parse driver); resolve/install treat it exactly as EMIT. Static is
  mode-independent in the live tree and stays so (`decl_*_static` take no mode).
- `struct DeclBase` (type + the volatile globals to re-apply per declarator), `decl_base_capture()`.
- `struct LocalDeclResult`: source/internal/backing names, final type, direct_funcptr, arrlen, total_elems,
  elem stride, bytes, narrowed_as_counter, `existing` Sym (found, or folded by `try_const_fold_local`), snapshots of
  `g_last_array_*`, `g_ptr_array_*`, `g_vla_pending` + `g_vla_dim_*` lexer snapshot, `g_funcptr_*`/`g_typedef_*proto`
  (`struct FuncptrProtoSnapshot`), `g_decl.is_extern/is_const/is_register/volatile*`; out: `sym`, `freshly_allocated`.
- `decl_resolve_declarator(base, mode, r)` -> OBJECT | FUNCTION | STOP (break, then `expect(';')`) | ABORT
  (return without `expect`). `decl_resolve_static_declarator(base, r)` -> OBJECT | ABORT.
- `decl_install_local(r, mode)`, `decl_prune_unreferenced_local(r, mode)`, `decl_install_static(r)`,
  `decl_finish_static(r)`.

## Effects of resolve (NOT read-only; documented in the struct comment, order preserved)
consume tokens; `parse_funcptr_declarator` writes `g_decl`, `g_funcptr_*`, `g_ptr_array_*`; `parse_array_declarator_dims`
writes `g_last_array_*`, `g_vla_*`, `current_field_array_elem_size`; `enter_for/block/static_local_rename` consume
ordinals, push the rename stack, may `fatal`; `declare_block_function` (function declarators); `try_narrow_*` run a
speculative AST build; `try_const_fold_local` may `add_local_known` and consume the initializer; `static_local_seq++`;
`error_here`; `g_for_decl_saw_nonobject`; static VLA error + `g_vla_pending = 0`.
Snapshots are taken at the END of resolve, which is where the legacy install read the live globals (nothing runs between).

## Non-mode differences preserved (flags/quirks, never unified)
1. missing identifier: EMIT/PROBE `error_here`+STOP (then `expect(';')`); SCAN and static ABORT silently.
2. `g_for_decl_saw_nonobject` set only for EMIT/PROBE on `(` declarators (never SCAN, never static).
3. redefinition error only SCAN when `!scan_mode` (top-level scan); EMIT silently reuses the existing Sym.
4. sizing: SCAN `type_size*total` computed before find (VLA: 2); EMIT `object_array_size` only when no existing Sym,
   after `check_local_object_complete`; static has its own `bytes` rules (`arrlen<0`/dims -> 0).
5. only EMIT sets `s->is_register`, only EMIT clamps first stride to `>0 ? v : 0`, const-fold `has_array` argument is
   `total_elems>0||dims` (EMIT) vs `arrlen!=0||dims` (SCAN).
6. only EMIT clears `g_vla_pending`; prune guard EMIT `!s->is_vla`, SCAN live `!g_vla_pending` (read after
   `scan_vla_bound_temporaries`, so kept live).
7. static: no parenthesised-array / function / rename-before-dims / extent / narrowing / const-fold; never applies or
   clears `g_ptr_array_*`; VLA is an error; rename + backing name come after sizing.
8. SCAN VLA install: `#vlasz`, `vla_scope_ensure_save_slot()`, `scan_vla_bound_temporaries()`; EMIT: `#vlasz`, save slot,
   `capture_vla_save_sp`, later `capture_vla_alloc`. Install order kept: Sym, `#vlasz`, `#vlasp`, bound temporaries,
   `#addrcache`, `mir_note_*`, `emit_debug_variable`, narrowed note, ptr_array clear, `capture_vla_alloc`.
9. prune (`nlocals--`, `local_size -= bytes`) assumes the Sym is last; unchanged, `!is_extern` guard kept.
10. `try_narrow_*` look-ahead (omits `g_last_array_*`, `g_ptr_array_*`, `g_funcptr_*`, `g_vla_pending` from
    `SpecParseState`): untouched, called at the same token position; recorded in the report for S2.

## Sub-steps (each: build, fast gate, RG over corpus+diagnostics (plain,stack,g,gline,nonarrow), trace diff)
1. `dcc_declarator.c` + `decl_parse_declarator` (SCAN/EMIT/PROBE) and the static twin: token walk through typedef
   composition and the renames (all before narrowing); bodies call it. Introduces DeclBase, LocalDeclResult.
2. `decl_resolve_*`: narrowing ladder, find/redefinition/const-fold, bytes, snapshots.
3. Install functions, drivers rewritten, legacy bodies + `capture_vla_alloc` (moved) deleted; dead parser globals
   grep-verified (expected none: all are still written by other parsers) and named; docs/CMake/skill/README map.

## Equivalence proof
RG: `build/dcc-parent` (base) vs new compiler over all `tests/*.c` + `tests/diagnostics/*.c`, five flag sets, raw
`.MAC`, stderr, stdout, rc (script `probe/s1/rg.sh`). Trace: env-gated `DCC_DTRACE` per-declarator dump (mode, scan_mode,
name, type, size, offset, dims, flags, nlocals, local_size, counters) built into scratch copies of the parent and of
mine (never in the worktree), diffed over the corpus and the fuzz sources. Plus SG, MIR host tests, ASan/UBSan run, fuzz.
