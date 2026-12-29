# S6, part 3b: operand types settled at lowering

Parent: 5c8a8bc7. Final code commit: 9ab56624 (branch `s6-operands`). Parts A, B and B2 of `execute-s6-part3.md`.

**The late pass over operand types is gone** (M6.binary_types), and so is the repair of `++` and `--` (D.incdec_type, M8.incdec). Lowering
decides these types once. Repair-free compiles go from 56.1% to 70.9%. The compiler source is 251 lines shorter (220 added, 471 removed under `src`). 64 tests are faster or
smaller, and none is slower or larger. The causes are in `s6d-causes.md`.

## Census (4261 compiles, M1 pair as bookkeeping)
| | before (d10751b6) | now (2b29d127, same code output as 9ab56624) |
|---|---:|---:|
| repair events | 26403 | 11729 |
| repair-free compiles | 2390 (56.1%) | 3019 (70.9%) |
| M6.binary_types | 11787 | 0, deleted |
| D.incdec_type | 2428 | 0, deleted |

Data: `reports/ast-coverage-s6d/`. The one extra failure in the census is a crash of the program generator (BLK1, seed 53976).

What the next counters give, cleared one after the other:
| Cleared | repair-free |
|---|---:|
| now | 70.9% (3019) |
| + M2.declared_constant | 73.2% (3121) |
| + the rest of M2 | 84.7% (3609) |
| + A1 | 90.9% (3875) |
| + A5, A2, A10, A12 | 95.6% (4073) |
| + MX | 98.3% (4187) |
| + M4, M5 and single cases | 100% |

## Why nothing reaches the deleted pass
- Lowering converts each operand to the operand type of its node. The other cases are pointers and offsets, which are words, and the causes in
  `s6d-causes.md`, each settled where the instruction is made.
- An instrumented compiler that logs each change the pass would make found none in 3060 compiles (tests, extended suite, BLK1, BLK2),
  and none in generated programs over all pairs of operand types.
- The deferral markers (D.*) that once left a type open are at 0 in the census.

## Landed
| Commit | Subject |
|---|---|
| 04b41557 | Let performance rows go down, checked in one place by every gate |
| 4c4866a1 | Keep a value in HL for a multiply by a constant |
| 942450de | Settle the operand types of switches, shift counts and VLA sizes at lowering |
| a1e18eb2 | Compute a discarded byte shift as an int at lowering |
| 33de2a14 | Type an update from the load of its operand at lowering |
| 5b14c324 | Give sizeof of a prefix update the type of its operand (BUG-308) |
| a240463e | Divide a pointer difference by the size its value points to (BUG-336, BUG-348) |
| 992f813a | Step by an element in a subscript of a row behind a comma (BUG-340) |
| 99206071 | Compare a pointer with a long null constant as a word |
| 1f01be1a | Delete the late pass over binary operand types |
| a3f6695d | Delete the repair of ++ and -- |
| 3fbe4153 | Accept a 32-bit step of a pointer (BUG-358) |
| 5f9065c6 | Stop a decision tree when the result is settled |
| ff249d73 | Leave the constant of a byte equality out of a register |
| 2b29d127 | Accept a comma expression with a float result as a value (BUG-359) |
| 7a89b19a | Say in the skill that old dead code is to be removed |
| 698078a8 | Look definitions up in the growing index while lowering |
| 9ab56624 | Use the growing index for the last two lookups of lowering |

## Performance
Measured against the parent on the whole suite, not against the recorded rows (see Remarks). 64 tests improve, none gets worse.
| | tests | total |
|---|---:|---:|
| cycles with dccpeep | 23 | -25037 |
| cycles without dccpeep | 64 | -748868 |
| size with dccpeep | 5 | -640 |
| size without dccpeep | 12 | -1664 |

Largest, without dccpeep: tmirhome -5.3%, tcmpfrm -3.6%, tvla -2.3%, tbytdag -1.5%. Most of the gain comes from 4c4866a1.
In that commit alone tenumshd is 52 cycles slower with dccpeep, because one function changes its selector. With the later commits it is 62 faster.

## Checks on 9ab56624
The mixed operand types, the output comparison, the census and the performance were measured on 2b29d127. The two commits after it change
only how a definition is looked up; their output is the same for all tests, plain and with `-g`.

| Check | Result |
|---|---|
| Proof | PASS 9/9; dead code 103 (limit 103) |
| Fuzz | BLK1 181 ok, 19 limit-only; BLK2 188 ok, 12 limit-only; FLT 118 ok, 2 invalid; FRONT 34 ok |
| Mixed operand types | 755 generated programs in 3 modes against clang: 0 regressions, 51 fixed. 8 are wrong on both sides in different ways: the generator lets the 32-bit `int` of the host show, and dcc is right for 16 bits |
| Sanitizers | PASS, 6004 compiles, no finding |
| Compile scaling | the same as the parent, with two new workloads (`updates`, `pointers`) that show the fault the review found |
| Review | NON-BLOCKING ONLY on 9ab56624. The first round was BLOCKING on compile time: new type lookups rebuilt the use cache for each `++`, `switch` and pointer step. 698078a8 repaired most of it and missed one place; 9ab56624 has the rest. No program was found that the parent compiles right and the branch does not. Some generated programs of slow batches were compiled but not run |
| prepush.py | 15 of 15 steps passed |

**Output against the parent** (1139 files, 5 option sets): 441 outputs of existing files get smaller, none gets larger. tfcmexpr with `-g` uses 8 bytes
more stack with the same code. The other differing files are the new tests.

## Found by the review, wrong on the parent too
- An inlined call does not convert its result to the type of the function (BUG-360, fixed on `s6-m2`).
- `g.b += c ? h : 3` with a bit-field `b` and a float `h` stores only the right side. To be recorded in the next part.
- Members and array elements that point to rows use the wrong step, as in BUG-277. `pg->q += k` with a long `k` was rejected before and now
  compiles with that same wrong step.

## Not landed
- BUG-332 (rows of a two-dimensional variable-length array) is not small: it needs run-time strides in three forms.

## Ideas for better code, not done
- A null compare and `>>` of an unsigned byte: done on the branch of the next part (`s6-m2`).
- `a[2] <<= 2` of a byte array goes through 16 bits with push and pop.
- `(*l)++` of a 32-bit value reads the pointer twice.
- HL could stay for more operations than the multiply. A first try without looking at the operation made wrong code, because some load the right
  side first.

## Remarks
- 495 recorded performance rows are higher than what the parent itself measures. A small loss can hide below such a row: that hid 12 to
  22 cycles in three tests at first here. This work only lowered the rows of the tests it changes.
- The `-gline` compile of one generated program takes 24 s, on the parent too (2.8 s without it).

## QUESTIONS FOR DAVE
1. May the 495 stale performance rows be lowered to the measured numbers, in a commit of their own?
2. The three questions of `s6c.md` are still open.
