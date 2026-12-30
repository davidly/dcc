# Type representation, landing 2b: rows in expressions

**Parked** on the local branch `types-rows2-parked` (84b80ea8) after two BLOCKING reviews (`types2b-review.md`). No regression against main is
known. Main rejects these programs and the branch compiles them to a wrong value, and that blocks also when the cause is recorded:

- A: a pointer whose only value is `*&t`. Old, on main without rows: `h(*&n)` of an `int n[4]`.
- B: three nested levels of `?:` over a pointer, with the peephole pass. Old, on main without rows.
- `sizeof *v` or `*v + 1` of a `cp **v` (`typedef char *cp`, BUG-323) in some lists. The brief of the review wrongly left out recorded bugs.

Commit 84b80ea8, parent 4a3fb49f, branch `types-rows`. The second half of the third version of landing 2 (`types2.md`), after 2a (`types2a.md`).

Every expression that points to a row knows that row: `*`, `[]`, `&`, a call, a cast, `+`, `?:` and `=` pass it on. "Landing 2 as built"
in `types-design.md` says how. It fixes BUG-198, 277, 280, 284, 299, 318, 328, 337, 355, 356, 367, 370, 371, 382, 384 and 385.

## The findings of the second review

| # | What | Fix |
| --- | --- | --- |
| 1 | An inlined parameter `St *(*p)[2]` read an address | The temporary gets the rows of the parameter. Also BUG-385 |
| 2 | `(&t)[0][1]` of an array of row pointers was rejected | An element may itself be a row pointer |
| 3 | `(*t)++` stepped by an element | The type of `*t` comes from the table |
| 4 | A row of structs without a prototype passed the struct | The row becomes a pointer. BUG-384 |
| 5 | A third pointer level gives wrong values | `Rp (*v)[2]` and its like are right in every scope. `char ***` stays BUG-323 |

Also: `-gline` no longer writes extra line records, and a sum of 800 terms `(*p)[1][k]` compiles in 0.7 s (4.3 s before, 0.6 s on main).

## The findings of its own review

The first version (8336965d) was BLOCKING (`types2b-review.md`). All four findings are fixed; test `trowslot.c`, matrix `r4.py` (1113 programs).

| # | What | Fix |
| --- | --- | --- |
| 1 | An inlined call with rows broke other calls that use the same argument slot | The table of declared names holds no rows for a slot, only the expressions of the body do |
| 2 | A second step from a row of an array of pointers | The step of an array object uses the size of its element type, not of what that points to |
| 3 | A `void *` argument of an inlined `row **` parameter | The body reads it through a cast to the type of the parameter |
| 4 | A cast to `T (**)[N]` lost its row | Every `*` in the parentheses counts, and the row comes from the table |

2 and 3 were wrong on main without rows too (`int32_t *tt[2][3]`, `int16_t *p`); those forms are right now.

## Known limit

`cp *a(grid q), **v;` with `typedef char *cp` was rejected on main and compiles since 2a. `*v + 1` then steps by one byte, as it does on
main when `v` is declared alone (BUG-323).

## Checks

- Lists of declarations against clang: all 16 parts (about 11000 pairs, 22000 programs), typedef lists (8068 programs) and three parts of
  the lists with a middle declarator (4194 programs). No program that is right on main got worse.
- Rows of pointers to rows, 600 programs in five scopes (`rp4.py`): 525 repaired, 75 rejected on both (`int16_t (*(*v)[2])[3]`).
  This check found that the first build of this version took the wrong row at file scope.
- Compile-time scaling twice on the fixed version: at the largest sizes within 4% of the parent, the same number of output lines.
- Proof 9 of 9 on 84b80ea8 (`types2b-proof.md`): no performance row raised, `ttdstr` lowered, dead code 2. Output differs only for the new
  tests, for `tdeclist`, `tgdeclst`, `tfpdecl` and `ttdstr`, which use row pointers, and for old reproducers of these bugs.
- Sanitizers: 7660 compiles, nothing found. Census (`ast-coverage-types2b/`): 520 repair events, 97.5% repair-free, as before.
- Second look of the review: BLOCKING, points A and B above. The four findings of the first look are fixed.

## Third version: the error for a lost pointer level (design, not built)

Dave agreed to it on 2026-12-30. `repro-s6/types/landing2/c3.py` has 308 programs: main and the branch agree on all. Wrong on both: `*v + 1`,
`++*v` and `sizeof **v` of a `char ***v` in any spelling (88). `(*v)[1]`, `v[0][1]`, `**v` and `***v` are rejected on both.

- `ct_declarator_if_needed` also reads a declarator whose `*` and base type have more than two levels. Symbol and member keep the true number.
- An expression node carries the true number of levels through `*`, `[]`, `&`, `+`, `=`, `?:`, a comma and a call.
- Lowering reports an error when the step or the size it is about to use is not the one of the true level. What is right by accident
  (`*v + 1` of an `int16_t ***v` steps by 2) stays accepted. The message must not advise a form that is wrong too.
