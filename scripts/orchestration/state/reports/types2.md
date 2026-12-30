# Type representation, landing 2: rows

**Parked.** Two reviews were BLOCKING (`types2-review.md`, `types2-review2.md`), so the rows are on the local branch
`types-rows-parked` (c1b69119, on b9514fcd: bc697bb3, caeff533, c1b69119). Only the independent fix of BUG-383 goes on alone,
branch `types-step`.

## What the parked branch does

"Landing 2 as built" in `types-design.md`. It fixes BUG-198, 277, 280, 284, 299, 318, 328, 337, 355, 356, 367, 368, 369, 370, 371
and 382 except for the forms below. The suite, the proof on 9 parts, the sanitizers, the scaling check and the census
(520 events, 97.5% repair-free) passed. The reviews found what those do not cover.

## Open findings of the second review

| # | Kind | What | Cause |
| --- | --- | --- | --- |
| 1 | right on main, wrong here | An inlined `St *(*p)[2]` parameter: `(**p)->y` reads an address | The level is lost in the MIR type of the argument temporary; line not found |
| 2 | right on main, rejected here | `get((&t)[0][1])`, `(*&t)[1]` with `int16_t (*t[2])[3]` | Not traced |
| 3 | rejected on main, wrong here | `(*t)++`, `++*t` of an array of row pointers, elements not two bytes | `mir_lvalue_type()` takes a pointer level off the type of an array. Not doing so for `base->is_array` made the step right in a private copy; nothing else was run |
| 4 | old fault, more spellings here | A row of structs passed to a function without a prototype | Now BUG-384 |
| 5 | old fault, more spellings here | A third pointer level gives wrong values | BUG-323; its entry speaks only of rejected programs and wrong calls |

Also to do, not blocking:

- With `-gline`, five tests get extra `;@dcc-line` records: `ast_row_copy` copies the union of `ctype` and `end_line` for an
  AST_COMPOUND node when an inline body is cloned. Do not copy it for that kind.
- A sum of 800 terms `(*p)[1][k]` takes 3.85 s, 0.43 s on main. Main has the same growth with a global `row *G`.
- `offsetof(struct S, m[1])` of a two-dimensional member counts elements on both.

## Tests

`repro-s6/types/landing2/`: `rv.py` (2906 programs of the first review, `python3 rv.py typ,ty`), `gen/` (its generators),
`review2/` (generators and minimal programs of the second review). Paths in them point to the scratch folder of the session.

## Decided

Dave agreed on 2026-12-30 to a third version in two landings: first the declarations at file scope (BUG-368, 369, 370, 382),
then the rows in expressions with findings 1 to 5 fixed.
