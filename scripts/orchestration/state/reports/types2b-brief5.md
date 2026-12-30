# Third look at types2b, final version

- Head: b6615755 (`~/dcc-wt/tyf`). Parent: 2bb515a0 = main (`~/dcc-wt/tyo`). Read only: no edits, builds, runs or git writes there.
- Private built copies: `/dev/shm/types2b-review4/wt/tyo`, and `wt/tyf`, which already holds the build of b6615755 (check that its `src` equals the commit).
- New since your last look (f72b07ce): `git -C ~/dcc-wt/tyf diff 05f2e735 b6615755 -- src`. 05f2e735 differs from f72b07ce only in `tests/host/mir_verify.c`.
- Rules on what blocks, limits and report form: `types2b-brief.md`.

## What is new

1. `ct_deep_levels`: a type that ends at a function counts as deep from two levels on; `ct_declarator_if_needed` and cast type names then keep the entry.
2. `mir_call_callee_base`: `*&x` is x; a `*` of an array or one that yields a function pointer is not stripped.
3. `ast_callable_expr_prototype`: one loop walks elements, `*`, `&`, steps, sums, assignments and commas to the base.
4. `ast_cond_void_arm` takes the code from the table. BUG-317 is retired; test `tfparr.c`.

## Task

1. Confirm findings 4 and 5 are gone, and 1 to 3 still are.
2. Break the new parts: function pointers with results and arguments of every type, structs, `?:`, casts, `void *` arms, and ordinary programs
   without function pointers whose types now take another path. Compare code size and cycles with main where main is right.
3. Known and accepted, if no worse than on main: BUG-325, 329, 330, 331, 333, 390.

At most 10 processes; no single command over 100 s; limit output and memory of every program run. Aim for about 30 minutes.
Add a section "Third look: b6615755" to `~/dcc-plan/reports/types2b-review4.md` and put the new verdict on its first line
(CLEAN, NON-BLOCKING ONLY or BLOCKING). Save findings as you go.
