# S6, part 4a: an identifier knows its declaration when it is built

Parent: 02e67cca. Final code commit: 2e58fbb2 (branch `s6-hidden`). Part A of `execute-s6-hidden-names.md`.

**No AST node keeps a hidden outer symbol any more, and both A1 counters are deleted.** Repair-free compiles go from 84.7% to 94.5%
(the plan expected 90.9%). No program got slower or larger; four have a smaller stack frame.

## Census (4261 compiles)
| | before | now |
|---|---:|---:|
| repair events | 8930 | 2040 |
| repair-free compiles | 3609 (84.7%) | 4025 (94.5%) |

| Counter | events before | compiles | events now | compiles |
|---|---:|---:|---:|---:|
| A1.ident_hidden | 3034 | 316 | deleted | |
| A1.hidden_sym | 1522 | 351 | deleted | |
| A5.ident_type_int | 3045 | 177 | 1044 | 25 |
| A10.block_enum_value | 379 | 21 | 310 | 18 |
| A12.call_result_int | 333 | 27 | 294 | 11 |
| A2.deferred_types_binary | 183 | 42 | 63 | 9 |
| A2.base_unresolved | 160 | 45 | 55 | 9 |
| MX.struct_unary_elide | 114 | 102 | 114 | 102 |

Data: `reports/ast-coverage-s6h/`. Table of causes: `reports/s6h-causes.md`.

## What was done
- Every hidden name came from a tree that is only looked at and then dropped; none from a tree that is lowered.
- The look-ahead for the range of a function's result can only use a body of expressions, `if` and `return`. It now looks at the tokens
  first, and does not parse `main` and most other bodies to drop the tree afterwards.
- An identifier of a declaration that has no symbol yet keeps the position of that declaration (`decl_pos`), not the outer symbol of the
  same name to be ignored later. `AstNode.hidden_sym` and the code that skipped it are gone.

## Commits
| Commit | Subject |
|---|---|
| 29b9ff6b | Let kview-gen rebuild a function that already had a view |
| f8018d9d | Look at a body's tokens before parsing it for a narrow result |
| fcc39ab7 | Name a pending declaration by its position, not by the symbol it hides |
| 12fde8de | Record BUG-369 to BUG-372 |
| 2e58fbb2 | Widen the range of one fuzz tally |

## Generated code
Programs in tests/ whose output changes: tbrstr, tsretmem, tblkfdec, tfuzzcon. The dropped tree had left the result slots of its calls in the
frame, 13 bytes in `main` of tbrstr and 16 in `main` of tsretmem. One performance row lowered (tbrstr), none raised.

## Checks on 2e58fbb2
| Check | Result |
|---|---|
| Proof | PASS 9/9: gate, comparison with the parent in three forms, fuzz, rows, dead code within the limit of 2 |
| Fuzz | BLK1 182 ok, 18 limit-only (one more ok than the parent, so the range of the tally is wider); BLK2 189 ok, 11 limit-only; FLT 118 ok, 2 invalid; FRONT 34 ok |
| Sanitizers | PASS, 6028 compiles, no finding |
| Compile scaling | same growth as the parent, two runs each |
| Review | CLEAN (`reports/s6h-review2.md`) |
| prepush.py | all steps passed |

## Bugs
Recorded, all older than this work, with programs in tests/known-bugs:
- BUG-369: at file scope, a declarator after a pointer is taken for a pointer too: in `char *a, b;`, `b` is a `char *`.
- BUG-370: an object of a typedef for a pointer to an array is taken for an array.
- BUG-371: a step of a cast to a row pointer, in an argument or a return, counts elements.
- BUG-372: an inlined chain of `if` and `return` does not convert its result to the type of the function.

## What did not land
The fix of BUG-368 and BUG-369 is on the local branch `s6-declarators-parked`. Two reviews found it BLOCKING, so by the rule it is
parked. Three classes are open, with minimal programs in `reports/s6h-review2.md`:
1. A later declarator when the base is a typedef for a pointer to an array: `Rp f(int16_t k), b = ...;`. A fix of BUG-370 removes this class.
2. An implicit `int` declaration after such a list keeps facts of the typedef before it.
3. `extern Fn **unused;` and `Fn *m, **n;`, which main accepts, become errors.

## QUESTIONS FOR DAVE
1. BUG-369 gives wrong code for a common line, `char *a, b;` at file scope. May its fix come first in the type representation, before the rest?
