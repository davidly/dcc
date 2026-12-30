# Type representation, landing 2b: rows in expressions

Branch `types-rows-fix3` (worktree `~/dcc-wt/tyf`), code commit a59f0709, parent 2bb515a0 (main with BUG-386 and 387). The second half of the
third version of landing 2 (`types2.md`), after 2a (`types2a.md`). The first try was parked as `types-rows2-parked` (84b80ea8); its sections are
kept below.

**Not landed.** The second look (`types2b-review3.md`) confirmed the nine findings as fixed but was BLOCKING again: `*(*v)++` of a `char ***v`
reads one byte (S1), `*q = *v` of an `int ***` is slower than on main (S2), some conditions on elements of an `int ***` are rejected (S3).
`execute-type-representation-2.md` says how to go on.

## The third version as built

| Commit | What |
| --- | --- |
| cabdc85a | Rows in expressions, as described below |
| ae78e07d, 381efb2f, b0c267ae | BUG-388; no guess for `&array`; BUG-389 (`strcpy` with `?:` in a large function) |
| 861f9518 | Rows and types stay in inlined bodies; steps of a `row ***`; a cast takes any row (BUG-307) |
| a59f0709 | Every level below a deep pointer has its own type (BUG-322, BUG-323, BUG-391) |

The review of b0c267ae was BLOCKING with nine findings (`types2b-review3.md`). It ended the plan to report an error where a type code runs out of
levels: main compiles some of those programs correctly (`f(**v)` of an `int32_t ***v`). Instead an expression below a pointer with more than two
levels keeps its entry in the type table, and the classifiers and MIR take its type code from there (`ast_deep_pointer_type`). The count of
levels in the AST node and the error are gone.

| # | Finding | Fix |
| --- | --- | --- |
| 1 | An inlined `void *` argument read an unset volatile mask | Set in `ast_new` |
| 2 | An inlined `char ***` parameter lost its levels | The clone copies every table type |
| 3 | `row ***x` stepped by the element of the row, `&x[0][1] - *x` was rejected | The step and the type come from the table |
| 4 | `(char *)**x` of a `row **` was rejected | A cast takes any row, also in a sum or a comparison |
| 5, 7 | The new error rejected valid programs | No error any more, the forms are right |
| 6 | `*&(int16_t){5}` was rejected | Only `*&` of an array or a struct literal is folded |
| 8 | `t = **pt` of `void **(*pt)[2]` | The type of the row's element comes from the table |
| 9 | `(p - f()) + 2` stepped by bytes, on main too | The check of the right operand overwrote the type of the left one (BUG-391) |

Matrices against clang, main and this version: `c3.py` 792 of 792 right (294 on main), `run2.py` 286 of 286 (74), `r4.py`, `ab.py`, `rp4.py` and
the scripts of the review (over 20000 programs; `h12.py` ran out of time, `h16.py` needs an argument) without a regression. The corpus compiles to the code of b0c267ae except for programs that were wrong
or rejected. Compile time: 3.53 s against 3.54 s (compiler), 2.35 s against 2.36 s (optimiser), best of two runs.

Left: BUG-317 (a call through `*` of an array of function pointers) and BUG-390 (`sizeof(char (*[3])[7])`), both as on main.

## Rows in expressions

Every expression that points to a row knows that row: `*`, `[]`, `&`, a call, a cast, `+`, `?:` and `=` pass it on. "Landing 2 as built"
in `types-design.md` says how. It fixes BUG-198, 277, 280, 284, 299, 318, 328, 337, 355, 356, 367, 370, 371, 382, 384 and 385.

## The findings of the second review of landing 2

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
main when `v` is declared alone (BUG-323). Fixed in a59f0709.

## Checks of the parked version

- Lists of declarations against clang: all 16 parts (about 11000 pairs, 22000 programs), typedef lists (8068 programs) and three parts of
  the lists with a middle declarator (4194 programs). No program that is right on main got worse.
- Rows of pointers to rows, 600 programs in five scopes (`rp4.py`): 525 repaired, 75 rejected on both (`int16_t (*(*v)[2])[3]`).
  This check found that the first build of this version took the wrong row at file scope.
- Compile-time scaling twice on the fixed version: at the largest sizes within 4% of the parent, the same number of output lines.
- Proof 9 of 9 on 84b80ea8 (`types2b-proof.md`): no performance row raised, `ttdstr` lowered, dead code 2. Output differs only for the new
  tests, for `tdeclist`, `tgdeclst`, `tfpdecl` and `ttdstr`, which use row pointers, and for old reproducers of these bugs.
- Sanitizers: 7660 compiles, nothing found. Census (`ast-coverage-types2b/`): 520 repair events, 97.5% repair-free, as before.
- Second look of the review: BLOCKING, points A and B above. The four findings of the first look are fixed.

## After the second look: 3a445344

| What | Cause | Fix |
| --- | --- | --- |
| S1 `*(*v)++` of a `char ***` read a byte | `++` and `--` lost the table type; the update loaded the pointer with a lost level | Both ask the table |
| S2 `*q = *v` slower than main | The store took its type from the address, so an empty conversion stood before it | The store asks the table; same code as main |
| S3 `(0, v[i][j])` rejected in `&&`, `\|\|`, `?:` | A comma was no pointer word | It is one |
| BUG-392 `if (p + 1)`, `(void *)p && k`, `while (p++)`, `if (p += n)` rejected, on main too | The check of a pointer word knew few forms, and `+=` asked for an unused result | It asks `ast_pointer_expr_type`; the condition is gone |

- The matcher `pointer-condition-main` (tptrcnd.c) counted four of the empty conversions; its positions and signatures are new, its output is byte-identical.
- The host test `mir_verify.c` said that `p += 1` with a used result is not supported. It is now, so the test expects it.
- Tests `tptrinc.c`, `tptrtst.c`. Row of `tptrdeep` lowered.
- Checks on 3a445344 against 2bb515a0: proof 9 of 9, sanitizers 7725 compiles without a finding, census 520 events and 97.5%, dead code 2. `c3.py` 792 of 792, `run2.py` 286 of 286 (it names `tyr`: change it to `tyf`), 15900 conditions on elements of `T ***`, 2024 functions with pointer conditions.
- Compile time was measured on ac186234 (3.53 s against 3.55 s of a59f0709), not again after BUG-392.
- Not done: the adversarial review of a59f0709..3a445344, z80-combine (part A) and the rebase on it, prepush, landing.

## After the reviews of 3a445344 and f72b07ce: b6615755

Both looks were BLOCKING (`types2b-review4.md`). What they found and where it is fixed:

- 1 to 3, a deep pointer to a function pointer (BUG-393): 05f2e735. `ct_deep_levels` counts levels that end at a function, a `*` that
  yields a function pointer is read, and `ast_value_is_pointer_word` is cached. Test `tfpdeep.c`.
- 4, `(*w)[1](x)` without its prototype, and 5, `(*tab)(5)` newly accepted and wrong: b6615755. This also fixes BUG-317 itself, so its
  reproducer is gone. `(*&f)(x)`, which crashed on main, is right as well. Test `tfparr.c`.

A type code cannot tell `F *p` from a function pointer whose result is a pointer, so two levels that end at a function already count as deep.
The reviewer's matrix p8 (2261 calls): 1073 right on both, 1172 repaired, 16 rejected on both (`(*p = f)(x)`), none wrong.
A callee such as `(*(p + z + z ...))(x)` with 1000 terms compiles as fast as on main (0.12 s); only the right operand of a sum is classified.
Still open and recorded: BUG-325, 329, 330, 331, 333.

## After the third look: bb0abaf6

The third look at b6615755 was BLOCKING for one older finding (6): `k ? (**v += 1) : 0` and `(**v += 1) != 0` for `char ***v`, right on main, were
rejected. `ast_pointer_expr_type` now takes an assignment to any pointer lvalue as a pointer (BUG-394), and `x[i] += n` may have a used result.
Testing that showed `*t = &y` of an array of struct pointers taken for a struct copy (BUG-316, also `*s.t`); `mir_lvalue_type` is fixed, and
BUG-324 is gone too. Test `tptrasg.c`; matrix `as.py` (18 lvalues, 6 operators, 16 uses, 7 types): 900 of 900 right, 260 of them on main.
Recorded: BUG-395, `(*(&f + k))(9)`. Found by the reviewer on both trees, not recorded in `compiler-bugs.md` yet: see `types2b-review4.md`, "Not blocking".
