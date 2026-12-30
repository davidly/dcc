# BUG-383 alone

`f(*p++)` of a global pointer could pass what `p` reads after the step. Commit e643c785, parent b9514fcd. The fix was made for the
rows of landing 2 (`types2.md`), which are parked; nothing here depends on them.

| | before | after |
| --- | --- | --- |
| argument steps, 128 programs | 102 right, 26 wrong | 128 right |
| repair-free compiles | 97.5% | 97.5% |
| performance rows raised | | 0 |
| dead-code entries | 2 | 2 |

Checks: scaling twice, within 2% but for one single run; proof 9 of 9 (only the new test's output differs); sanitizers, 7605 compiles;
review CLEAN (`step383-review.md`); census `ast-coverage-step383/`.

Recorded, both also in the parent: BUG-384 (a row of structs passed to a function without a prototype) and BUG-385 (an inlined
function reads a row of `char *`).
