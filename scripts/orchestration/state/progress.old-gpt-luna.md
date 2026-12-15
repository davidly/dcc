# AST-binding plan progress (cross-session memory; outside the repo)

Plan: ~/dcc-plan/ast-binding-plan.md. One entry per finished batch: commit subject, gate results, open issues.

## Sessions
- Session 1 (started): wave 0 = B0 only.

## Finished batches
(none yet)

### B0 — "Add DCC_BIND_STATS counters to measure late binding in the AST path"
Gates: RG 4638 pairs identical; SG clean except pre-existing strict-env diagnostics failure (tests/diagnostics/va-arg-struct-cursor-pointer.c: "MIR completeness failed" vs "MIR emission is required"; identical on parent; B5 must fix). No existing perf row changed.

### B1 — "Bind block-scope function declarations and static function-pointer locals at AST build"
- Known-bug numbering starts at bug097 (history used 001-096). Parked bug097-103 were promoted to tests/tblkfdec.c, tests/tstfptr.c; parked copies deleted (run-known-bugs: 0 reproducers).
- New: ast_decl_span_bind_functions (runs BEFORE ast_decl_span_bind_tags and drops enum constants its base-type parse adds, else E0520), declare_block_function, Sym.block_declared, diagnostics/blk-fn-conflict.c, 2 perf rows (added only).
- skip_prototype_function_suffix still used for funcptr-returning declarators/for-init; A12 int fallback is for undeclared callees only (nothing to delete).
- Gates: build, unittest 497, diagnostics 182, known-bugs 0, diff --check, strict runall (+no-stack-check) only pre-existing va-arg diagnostics failure, frontend 1-34 and BLK1 0 mismatches. No existing perf row changed.
- Open issues: none. Next: B2 (wave 1 continues).

### B2 — NOT STARTED (investigation notes, session 1 end)
Repros q1-q4 from plan B2 all still fail on the live build in peep and nopeep (sizeof *q=4 not 12; nested-block row[1][1] wrong; `row - m[0]` E1002; `(*garr())[2]` E1002). Parked repros were removed again (re-create from the plan's snippets; known-bug numbering restarts at bug097 since nothing committed there).
Findings:
- sizeof: ast_sizeof_expr_value (dcc_ast_build.c ~533) has no AST_UNARY '*' / pointer-to-array case; row bytes = Sym.elem_size when !is_array && ptr && dim_count>0.
- `row - m[0]`: ast_pointer_diff_supported (dcc_ast_classify.c ~2516) rejects any no_deref operand; m[0] comes from ast_index_array_row_ptr_type with no_deref=1. Lowering stride comes from mir_pointer_arithmetic_stride (dcc_mir.c ~2537), all by-symbol (mir_pointer_array_root, Sym.elem_size/dims).
- Function returning pointer to array: no ret_row_* on Sym; copy_funcptr_prototype_to_sym is the hook.
- By-symbol row recovery is spread over ast_expr_is_array_row (build.c ~397), ast_index_array_row_ptr_type, ast_pointer_expr_type, mir_pointer_arithmetic_stride, mir_index_result_is_array; the plan's AstNode row_* field must feed all of them without moving the 2-D perf rows (tszmdim a1 tblkcopy tfuzzclo).
Wave 1 status: B0, B1 committed. Remaining: B2..B8. Start next session with B2 (or B3/B4/B5... any order permitted by §5.1; B5 and B7 are independent).
