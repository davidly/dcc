# B5 design: typed va_* AST nodes (GV1-GV4)

## Nodes (dcc_ast.h, after AST_DIVMOD_CALL; macro AST_LAST_KIND, ast_kind_is_va())
- AST_VA_START: a = cursor lvalue, b = last-parameter ident, type void.
- AST_VA_ARG:   a = cursor lvalue, type = fetched type T (bound at build; scalar, pointer or struct by value).
- AST_VA_END:   a = cursor lvalue, type void.        AST_VA_COPY: a = dst cursor, b = src cursor, type void.
Cursor = lvalue of pointer type (ident, `*q`, `s.ap`, `aps[i]`, `p->ap`). The builder checks it (precise
errors: not an lvalue / not a pointer / array). An unresolved identifier root (nested-block va_list) skips the type
check and is declined by the gate exactly as today; no pending state.

## Builder (dcc_ast_build.c)
`p_primary` TOK_ID branch recognises `__va_start/__va_arg/__va_end/__va_copy` like `__offsetof` and calls
`ast_build_va_builtin`; postfix tail then applies (`va_arg(..)->b`, `.m`, `[i]`). `__va_arg(ap, type)` parses the
second argument with `parse_type_name_dimensions` (as casts do). Dead: the `__va_arg` branch of
`ast_expr_is_pointer_assignment_rhs`. `ast_kind_name`/`ast_dump`: new names (children via a/b, generic).
stdarg.h: `va_arg(ap,type)` -> `__va_arg(ap,type)`; `va_copy(d,s)` -> `__va_copy(d,s)`. No DCCRTL change
(`git grep __va_arg` outside the compiler: stdarg.h only).

## Walkers (every place that lists AST_CALL or a generic recursion over a/b/c/d/list)
Generic recursions need no change because the nodes use only a/b: ast_dump, ast_expr_references_ident,
validate_symbols, ast_process_expr_metadata, ast_stmt_decl_touches_name, ast_find_* divmod scans, sz_visit
default (children), licm default (overflow = conservative decline, same as the old call), narrow_expr_bound.
Changed:
- ast_expr_has_side_effects: all four kinds side-effecting (was AST_CALL).
- dcc_array_narrow.c narrow_collect_deps: do not look inside (was `AST_CALL return`).
- dcc_mir.c: mir_expr_ast_child (children a/b so preflight validates them); mir_inline_tree_contains_call,
  mir_sizeof_operand_unreplayed, mir_small_loop_body, mir_small_nested_loop_body (treated as calls, so loops with va
  nodes are never unrolled, as before); coverage loops bound `<= AST_LAST_KIND`.
- Gate: ast_other_supported_uncached (VA_START/END/COPY/ARG), ast_value_is_plain_int/long_word/float_word/
  pointer_word, ast_pointer_expr_type (pointer-typed va_arg), ast_struct_addr_expr_supported (struct va_arg, which makes
  it a struct value in assignment/init/argument/return/member-base/discarded contexts), ast_member base type
  (`va_arg(ap,struct S).m`), pointer assign rhs, long assign, ast_call_named_args_supported (drop `__va_*`).
  One helper `ast_va_arg_type()` / `ast_va_cursor_supported()` in dcc_ast_classify.c owns the cursor rule:
  plain identifier with a symbol, else the cursor reads as a pointer word (ast_pointer_expr_type or
  ast_value_is_pointer_word + ast_expr_supported).

## MIR (dcc_mir.c)
Plain cursor (AST_IDENT, local/param frame symbol, found by mir_ident_symbol): the existing MIR_VA_START/VA_END/VA_ARG
instructions, field for field as today (byte-identical output; RG proves it). Struct va_arg: the cursor value, then
`cursor += max(size,2)`, as the AST_CAST special case did.
Any other cursor: `addr = mir_lower_lvalue_address(a)`; `cur = LOAD_INDIRECT addr` (pointer word);
`next = cur + step`; `STORE_INDIRECT addr,next`; scalar value `LOAD_INDIRECT cur` typed T, struct value = `cur` (an
address, consumed by the struct-address paths: mir_lower_lvalue_address and mir_lower_struct_value_address default
to mir_lower_expr, which returns it). va_start: `addr(last) + max(size,2)` stored through addr(cursor). va_end: store 0.
va_copy: `*addr(dst) = value(src)` (pointer store; plain ident src loaded as MIR_LOAD, others LOAD_INDIRECT).

## Deleted (dead after the migration)
ast_va_builtin_supported, ast_va_arg_deref_type, ast_va_arg_struct_type, ast_long_va_arg_self_assign_supported (+ its
gate hook, decl in dcc_ast.h/dcc_ast_internal.h), va branches in ast_deref_plain_int_read / pointer_word / long / float,
ast_pointer_assign_rhs_supported and the long self-assign case in the assignment gate, the va guard in
ast_struct_addr_expr_supported, MIR: the struct-va_arg AST_CAST special case, the `*(T*)__va_arg` MIR_VA_ARG case, the
`__va_arg` call guard and `__va_start/__va_end` branch of AST_CALL lowering, `"__va_*"` names in
ast_call_named_args_supported.

## Verification
- RG: raw .MAC identical (no flags, -g) vs build/dcc-parent for tvastruc tvariad tvapinit tvalong tvaiyhom, then all tests/*.c.
- New: tests/tvatyp.c (+baseline, perf row), tests/diagnostics/va-arg-lvalue.c, host AST-walk check
  (scripts/tests/test_va_ast_kinds.py drives a program holding every new kind through DCC_AST_REPORT/dump walkers).
- Fixtures: va-arg-struct-cursor-pointer.c (+ unit test) replaced by a positive case in tvatyp.c;
  mir-required-after-reused-label.c rewritten without va_arg (same purpose); compiler-bugs.md row for the old
  limitation replaced by the new row.
