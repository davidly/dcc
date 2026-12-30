# Type representation, landing 2a: declaration lists

Commit a74985b4, parent 550e2812. BUG-368 and BUG-369. It is the first half of the third version of landing 2 (`types2.md`).

Each declarator of a list at file scope, or in a typedef, starts from the declared type and the array of its typedef: `T a, b;` is
`T a; T b;`. Before, the pointers of the first declarator belonged to all (`char *a, b;`), and a parameter list, a bound or an
initializer replaced what the parser knew about the typedef.

| | before | after |
| --- | --- | --- |
| lists compared with clang, about 9900 | | none worse, about 2600 repaired |
| `row (*p)[2]` of an array typedef | rejected | right |
| repair-free compiles | 97.5% | 97.5% |
| performance rows raised | | 0 |
| dead-code entries | 2 | 2 |

Exceptions, all removed by landing 2b: over an array typedef `**p` and `*t[2]`, and every later declarator over a typedef of a row
pointer, keep what an earlier declarator left. Alone they are wrong today (BUG-277, BUG-370), and some lists are right only by accident.

Checks: scaling twice, within 4%; proof 9 of 9, only the three new tests differ; sanitizers, 7620 compiles; census
`ast-coverage-types2a/`. The review (`types2a-review.md`) was BLOCKING once: `T *v` of a typedef with two pointer levels compiled to
a wrong value, and the parent rejects it. It is rejected again, and the second look was CLEAN.

BUG-370 and BUG-382 moved to landing 2b: they let in programs that need the rows of expressions.

Found after the landing: `cp *a(grid q), **v;` (`typedef char *cp`) was rejected before 2a and compiles now, and `*v + 1` steps by one byte
(BUG-323). By the rule for newly accepted programs this should have blocked. The same declaration of `v` alone was wrong before too.
