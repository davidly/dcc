# Review brief: types2b, rows in expressions

You review one commit of the C compiler dcc (host: Linux; target: Z80 CP/M, int and pointers are 2 bytes, long and float are 4).
Try to break it. Nobody has seen your findings before; a clean verdict must be earned by programs that ran.

- Head: worktree `~/dcc-wt/tyr`, commit "Give every expression the type of the row behind it". Parent: `~/dcc-wt/typ` (4a3fb49f). Both are built.
  Do not edit, build, check out or run `runall.py` in either. Do not touch `~/GitHub/dcc` or any other worktree. No git writes, no pushes.
- Read: `git -C ~/dcc-wt/tyr diff 4a3fb49f HEAD -- src`, `~/dcc-plan/reports/types2b.md`, `types2-review2.md` (what blocked the last version; confirm
  that each finding is fixed, in more shapes than its example), and "Landing 2 as built" in `types-design.md`.
- Tools you may copy to your own folder and change: `~/dcc-plan/repro-s6/types/landing2/` (`m.py` compiles and runs a program with clang and
  both trees; `rp4.py`, `dl.py`, `r3.py`, `f1.py`, `rv.py`, `gen/`, `review2/`). Work only in `/dev/shm/types2b-review`.
- The machine also runs a proof. Use at most 6 processes, `nice -n 19`, and make each script end in about a minute. Limit the output of every
  program you run (`ulimit -v 2000000`, `timeout 5`, `head -c`).

## What to look for

1. A valid program that is right on the parent and wrong, rejected or slower on the head. This blocks.
2. A program the parent rejects that the head compiles to a wrong value. This blocks, except where compiler-bugs.md already names the form.
   `char ***` and other third pointer levels without an array between them are BUG-323.
3. Compile time or memory that grows faster than linearly where the parent's does not.
4. Crashes, uninitialised reads, state left over from one declaration or inlined call to the next.

Pay attention to: inlined functions with row parameters called more than once with different argument types, and nested; the temporaries of
those calls; members, statics, file scope, K&R parameters, prototypes, function results; rows of structs, floats, longs, bytes, pointers,
function pointers and pointers to rows; `?:`, comma, casts, `&*`, `*&`, negative and run-time subscripts; `sizeof`; initializers with
addresses of rows; two- and three-dimensional rows; ordinary programs without rows, whose code must be the same as the parent's (new tests
apart); `mir_eliminate_dominated_indirect_loads`, whose result must be the same as before.

## Report

Write `~/dcc-plan/reports/types2b-review.md`: first line `CLEAN`, `NON-BLOCKING` or `BLOCKING`; then each finding with a minimal program, the
results of clang, parent and head, and the cause as far as you followed it, saying what you did not trace; then what you tested, with counts.
No trailing spaces, no addresses of people. Your last message: the verdict and one line per finding.

## Second look

The head is now 84b80ea8 (amended, rebuilt); the parent is unchanged. The difference to what you reviewed: `git -C ~/dcc-wt/tyr diff 8336965d 84b80ea8`.
"The findings of its own review" in `types2b.md` says how each of your findings was fixed, `r4.py` in `landing2/` is the matrix for them.

1. Confirm that findings 1 to 4 are gone, in more shapes than `r4.py` and your own examples.
2. Attack the fixes: `slot` in `mir_note_declared_symbol()`; `is_void` and the cast in `mir_clone_inline_expr()` (`void *` results of calls, members and
   array elements as arguments, `const void *`, arguments with side effects, parameters that are written, nested inlining, struct and float
   parameters, a prototype that differs from the definition, variadic or unprototyped calls); the step in `mir_pointer_arithmetic_stride()` and
   `mir_pointer_array_stride()` for arrays of two and three dimensions of every element type; `g_type_name_row` and the pointer count in
   `parse_type_name_dimensions()` (`sizeof`, `offsetof`, `va_arg`, compound literals, casts to function pointers).
3. Compare the code of the test corpus with the parent again, and compile time for many inlined calls with `void *` arguments.

Same limits and the same rules for the verdict. Put the new verdict in the first line of `types2b-review.md` and add a section "Second look"; keep
the old text below it.
