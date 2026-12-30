# Second look: types2b, third version, after your report

- Head: worktree `~/dcc-wt/tyf`, commit a59f0709. Parent: `~/dcc-wt/tyo` (2bb515a0). The commit you reviewed (b0c267ae) stays built in
  `~/dcc-wt/tyr`. Do not edit, build or check out any of them, and do not run `runall.py` there. No git writes, no pushes.
- Changes since your report: `git -C ~/dcc-wt/tyf diff b0c267ae HEAD -- src`. Tests: tcastrow, tptrlev, tptrsub, tvoidpp, and more in tptrdeep and tarrcast.

## What changed

Findings 2, 5 and 7 had one cause: a count of levels beside a type code that cannot hold them, and an error where it ran out. Both are gone.
An expression below a pointer with more than two levels now keeps its entry of the type table, so `*v`, `**v`, `v[i][j]` have the type that C
gives them (`ast_deep_pointer_type`, `ast_index_deep_pointer_type`, `ast_row_bind_type`, `mir_deep_step`, `ct_is_kept`). An array of `T **`, the
address of a `T **` object and a pointer to a function with such a result count too. Finding 1: the volatile mask is set in `ast_new`. 3 and 4: the
step asks the table, and a cast takes any row. 6: only `*&` of an array or struct literal is folded. 8: the row's element type comes from the
table. 9: `p - f()` keeps its type (BUG-391). New besides: `*q` of a `void **` is a pointer (BUG-322).

BUG-317 stays open and is the same on both trees for each of 24 call forms: a call through `*` of an array of function pointers.

## Your task

1. Confirm that each of your nine findings is gone, also with other types, storage and spellings than in the reports.
2. Try to break the new code. It is wider than the one you read: more expressions keep a type, so a mistake can now reach programs that
   had none. Go for ordinary programs with `char **`, `void **`, `int **`, struct pointers and arrays of them first (a false error or a slower
   program there is the worst case), then inlined functions, then three and four levels, rows, function pointers and global initialisers.
3. The rules on what blocks, the limits on processes and time, and the form of the report are those of `types2b-brief.md`. One addition:
   where a program is newly accepted and wrong, also compile the wrong expression alone on the parent. If it is wrong there too, list the
   program under its own heading, "newly accepted, old fault", and say so in the verdict line, so that the decision can be made openly.

Work in `/dev/shm/types2b-review3`. Add a section "Second look" at the top of `~/dcc-plan/reports/types2b-review3.md` with a verdict line of its own; keep
the first report below it. Your last message: the verdict and one line per finding.
