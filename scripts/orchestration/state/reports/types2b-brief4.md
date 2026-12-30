# Review of types2b, final version

- Head: 3a445344 (`~/dcc-wt/tyf`). Parent: 2bb515a0 = main (`~/dcc-wt/tyo`). Read only: no edits, builds, runs or git writes there.
- Private built copies for all runs: `/dev/shm/types2b-review4/wt/tyf` and `wt/tyo`. All scratch in `/dev/shm/types2b-review4`.
- New since the last look: `git -C ~/dcc-wt/tyf diff a59f0709 HEAD -- src`. Whole change: `diff 2bb515a0 HEAD -- src`.
- Earlier report: `types2b-review3.md` (its second look was cut short). Rules on what blocks, limits and report form: `types2b-brief.md`.
- Scripts of earlier looks: `~/dcc-plan/repro-s6/types/landing2/review3b/` and `forms/` (`pv.py`, `pf.py`, `cond.py`). They name old folders and trees:
  copy them and set paths first (run2.py names `tyr`).

## What is new

1. `++` and `--` keep the table type of the operand (`ast_row_bind_value` in `p_unary_operand`, `p_postfix_tail`); `mir_lower_incdec` loads with it.
2. A store through `*q` or `q[i]` takes its type from the table (`mir_table_type`, AST_ASSIGN in `mir_lower_expr_impl`).
3. `ast_value_is_pointer_word` accepts a comma, and any other node for which `ast_pointer_expr_type` holds (BUG-392). Look at ALL its callers.
4. `p += n` with a used result is supported for a pointer variable in every context (`ast_assign_supported`), not only in a discarded one.
5. The matcher `pointer-condition-main` got new positions and signatures; its output for tptrcnd.c is byte-identical.

## Task

1. Confirm S1, S2, S3 and findings 1 to 9 of the earlier report are gone.
2. Break the new parts. Ordinary programs first: conditions, `?:`, `&&`, `for`, `while`, inlined functions, volatile pointers, struct members,
   function pointers, `va_arg`, frames over 127 bytes, `-fno-narrow`, with and without dccpeep. Then `T ***`, rows, and `+=` on every kind of lvalue.
3. Wrong code or a crash in a program that main rejected blocks too, unless the wrong expression alone is wrong on main; then list it under
   "newly accepted, old fault". Slower or larger code than main where main is right blocks.

Known and accepted: BUG-317, BUG-390, `(int *)(long)k` as a condition rejected on both.
At most 10 processes; no single command over 100 s; limit output and memory of every program run. Aim for about 40 minutes.
Write `~/dcc-plan/reports/types2b-review4.md`, verdict on the first line (CLEAN, NON-BLOCKING ONLY or BLOCKING). Save findings as you go.
