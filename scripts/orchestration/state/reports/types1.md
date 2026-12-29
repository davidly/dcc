# Type representation, landing 1: the table, and BUG-381

Parent: c34d8f3a. Final code commit: df246def (branch `types-table`). Design: `types-design.md`.

A type is an `int` with two pointer levels and eight bits for the struct number; everything else about it is spread over parser globals and
fields. `src/dcc/dcc_ctype.c` adds a table of derived types (pointer, array, function over a scalar or struct), where equal types have equal
numbers, and a recursive declarator reader that follows the grammar. This landing changes no generated code. Ordinary compiles use the table
for the base type of a declaration only.

With `DCC_CTYPE_AUDIT=1` the reader reads each declarator before the old parser does, and prints a line where the two disagree: typedefs,
locals, statics, globals, members, parameters and function results. AST nodes follow in landing 3.

## Bugs
- BUG-381 fixed: the 256th struct had size 0. A program with more than 255 structs is now refused. Tests: `too-many-structs` (diagnostics)
  and tstru255.
- BUG-382 recorded: `int f(A z[2])` with an array typedef `A` reads `z` as a pointer to a pointer. For landing 2.

## What the audit shows
1366 programs: the output is that of the parent, with the audit and without it. 10 distinct lines are left. All of them are faults of the old
fields: BUG-198, 277, 367, 368, 369, and the pointers to an array typedef in the probe hb2.c. Script: `repro-s6/types/ctype-audit.py`.

## Reviews
- `types1-review.md` (72d30555): BLOCKING. A program with exactly 255 structs was refused when one was local and had no tag. Repaired: such a
  struct has a spare entry while it is parsed again. The audit also changed the numbers of structs under `-g`; repaired.
- `types1-review2.md` (df246def): NON-BLOCKING. An anonymous struct inside a local anonymous struct still cannot use all 255 numbers; the
  parent has this too. A harmless 256th struct is refused, as announced.
- Gaps of the table that are harmless until ordinary compiles read declarators with it: `types-design.md`, "Left by the review of landing 1".

`src`: 565 lines added, 20 removed.

## Checks on df246def
| Check | Result |
|---|---|
| Proof | PASS 9/9 |
| Output against the parent | only `too-many-structs` differs, as intended |
| Fuzz | BLK1 181 ok, 1 invalid, 18 limit-only; BLK2 189 ok, 11 limit-only; FLT 118 ok, 2 invalid; FRONT 34 ok |
| Sanitizers | PASS, 7600 compiles, no finding; one of the 5 modes runs the audit |
| Census | 520 events, 97.5% repair-free, both unchanged (`reports/ast-coverage-types1/`; the column of main is the census of 2dc20f64, whose compiler is the same) |
| Prepush | passed |
| Performance rows | none raised, tstru255 added |
| Compile scaling | no change in two runs each |

## QUESTIONS FOR DAVE
None new. Two are open: BUG-369 first in the type representation (suggested: yes, it is in landing 2), and A10.block_enum_value as a
bookkeeping counter (suggested: yes).
