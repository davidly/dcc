# What M6.binary_types corrected (S6, part 3b)

Measured on main 5c8a8bc7 with a copy of the compiler that logs every change
the pass makes: tests, extended suite, BLK1 and BLK2 in three option sets each
(default, stack check, no narrowing), 4593 compiles. A change is one corrected
field; the counter in the census counts one event per compile and instruction,
so its numbers are smaller.

"Only this cause" are the compiles whose changes all have this cause.
"Repair-free alone" are those of them that no other counter touches: they become
repair-free when this cause alone is cleared.

| Cause | changes | compiles | only this cause | repair-free alone |
|---|---:|---:|---:|---:|
| The comparisons of a `switch` have no comparison type, and the case constants keep the narrow type of the condition | 43050 | 1431 | 201 | 69 |
| The constant count of a 32-bit shift is an `int` | 11121 | 1374 | 147 | 69 |
| A byte shift whose result is not used, with a word count | 1398 | 822 | 12 | 12 |
| `++` and `--` of a `_Bool`: the constant 1 is a `_Bool` | 1455 | 585 | 3 | 0 |
| The size of a variable-length array with a `long` bound | 1980 | 531 | 0 | 0 |
| `++` and `--` of an operand whose type the AST does not give (also D.incdec_type) | 762 | 318 | 15 | 0 |

1626 compiles had a change. With all causes cleared, 168 of them are repair-free.

The guess in the prompt was right: these are ordinary types that lowering left
open. None of the six comes from a missing name.

One more cause does not occur in the corpus. A generated table of operand types
found it: a pointer compared with a `long` null constant (`p == 0L`) was widened
to four bytes.
