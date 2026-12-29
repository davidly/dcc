# S6, third part: `sizeof` settled at lowering, and 17 older bugs fixed

Parent: 7b7d199e. Final code commit: d10751b6 (branch `s6-types`, on b57c4744). Part 1 of `execute-s6-types.md`, and what could be landed
of Part 2. Part 3 (operand types at lowering) was not started, as Dave asked.

**The `sizeof` step landed.** An operand of `sizeof` is bound to its declaration when the tree is built, and the late patching by name is
gone (D.sizeof and M3.deferred_sizeof). Repair-free compiles go from 49.6% to 56.1%. It needed BUG-339 and BUG-334 fixed first.

**BUG-316 and BUG-317 (Part 2) stay open**, on local branches. Reviews blocked each of them twice.

## Census (4261 compiles, M1 pair as bookkeeping)
| | before (7b7d199e) | now (d10751b6) |
|---|---:|---:|
| repair events | 82304 | 26403 |
| repair-free compiles | 2112 (49.6%) | 2390 (56.1%) |
| D.sizeof | 44874 | 0 |
| M3.deferred_sizeof | 11027 | 0 |

Data: `reports/ast-coverage-s6c/`.

What the next counters give, cleared one after the other:
| Cleared | repair-free |
|---|---:|
| now | 56.1% (2390) |
| + M6.binary_types | 64.6% (2751) |
| + D.incdec_type | 69.6% (2964) |
| + the rest of D, M6 and M8.incdec | 70.6% (3007) |
| + M2 | 84.3% (3590) |

## Landed
| Commit | What |
|---|---|
| 3b4c2cd2 | The `sizeof` step |
| 29d09ba4 | BUG-319, 320: an `int` array or `register int` before an inner block with a tag or a function was rejected |
| 38a6334a | BUG-321: a pointer set once to `&*a` read the address, not the element |
| 3b0d0b82 | BUG-326: wrong frame slot for a variable-length array in a function with more than 128 bytes of locals |
| 39f64fb5 | BUG-338: `(&m[0])[1][0]` of a local array read the wrong row |
| 30f03b3c | BUG-339: an enumerator that measures the name it hides was evaluated twice, with two values |
| edde5272 | BUG-334: an array bound that measures the array it hides |
| 2ef9c225 | BUG-341: a pointer set once to `&z` was wrong where the local `z` hides a global array |
| de267a8a | BUG-342: a struct member that measures the name its declarator hides |
| 03b4d46f | BUG-343: enumerators of a `static inline` function that hide a name |
| f209f2a2 | BUG-327, 344: an enumerator that hides a type name (`(x)-1` was read as a cast) |
| 4c8d2918 | BUG-345: an enumerator that hides an object of a nested block, used in its own declaration |
| e009d5c9 | BUG-346: `for (b = 0; b < 7; b++)` never ended where the local `b` hides `enum { b = 4 }` |
| 3c2b2416, 2152debb, 46e0dee2 | BUG-347: nested variables of one name and type could share storage |
| 9abb9942 | BUG-349: `-gline` gave some block variables the location of another variable |
| 2152debb | BUG-350: `sum += 1` right after an `if`, in a function with a variable-length array, read a stale value |
| e9a3614f, 95599a45, 2152debb, fa29ae7d, d10751b6 | Open bugs recorded: 322 to 325, 328 to 333, 335 to 337, 340, 348, 351 to 357 |

All were on main before this work, most of them wrong code without a message. fa29ae7d also holds a fix of BUG-351 that d10751b6 takes out.

## Not landed
| Item | Local branch | Why |
|---|---|---|
| BUG-316, with 322, 330, 337 | `s6-sizeof-parked3` | Reviews 4 and 5: spellings with `void *` elements rejected or wrong |
| BUG-317, `(*f)(5)` | `s6-callee-parked` | Reviews 1 and 3 |
| BUG-351, `sizeof t[1][0]` of `long *t[2]` | `s6-sizeof-elem-parked` | Reviews 8 and 9: the type of the element has lost a third `*` (BUG-323) or a row (BUG-355), so other forms became wrong |

These four, 316, 317, 351 and 355, with 318, 323, 325, 329, 331 and 356, have one cause: a type cannot hold more than two pointer levels, or a row
behind a pointer element. A type that holds them would fix them together. One fix per spelling has failed three times.

## Checks on d10751b6
| Check | Result |
|---|---|
| Proof | PASS 9/9; dead code 103 (limit 103) |
| Fuzz | BLK1 181 ok, 19 limit-only; BLK2 188 ok, 12 limit-only; FLT 118 ok, 2 invalid; FRONT 34 ok |
| Performance rows | 0 changed, 16 appended |
| Sanitizers | PASS, 5984 compiles, no finding |
| Compile scaling | the same as the parent, three runs each; `locals 60` showed one 50 ms timer step more, with a finer timer 0.020 s in both |
| prepush.py | 15 of 15 |

**Differences in output against the parent.** No existing test changes its code. With `-g`, tszmdim.c gets smaller. With `-gline`, 31 existing
tests have other debug locations and the same instructions (BUG-347, BUG-349). The other differing files are the new tests. Two probes (o1.c, o2.c) differ
in debug locations too.

## Reviews
1 to 5 blocked BUG-317 (1, 3), BUG-316 and `sizeof` (4, 5); 2 passed. After Dave asked for BUG-339 and BUG-334 the count for `sizeof` started again.

6. e9a3614f: NON-BLOCKING ONLY. Its remarks led to BUG-345 to 348.
7. 9abb9942: BLOCKING on BUG-347, first time (an outer variable first used after its inner one). Fixed in 2152debb.
8. 46e0dee2: BLOCKING on BUG-351, first time.
9. fa29ae7d: BLOCKING on BUG-351, second time. Taken out.
10. d10751b6: CLEAN.

No review from 6 on faulted the `sizeof` step.

## Remarks
- `char x[sizeof x]` that hides a variable-length `x` is now rejected (DCC-E0001). The parent compiled it with a wrong size.
- DCC_BIND_AUDIT=1 stops on some programs with `type bound=33 live=2` or the reverse. The parent does so too, and the code is right.
- The scaling run found a slow-down that every other check missed: the first fix of BUG-347 made 1000 blocks of one name twice as slow.
- `check-compile-scaling.py` cannot see differences under 50 ms, because `subprocess.run(timeout=...)` polls in steps of 50 ms.
- `chk.sh` limits the time of a program and not its output. Two endless programs filled the memory and the machine had to be restarted.
- Stopped test runs left 11 GB in /dev/shm, which is memory. The first prepush run failed with "write failed", and VS Code crashed at about
  that time. The folders are removed. `runall.py` could delete the folder of a run that is stopped.
- `hosts.conf` uses the ssh name `dgbee` for bee.

## QUESTIONS FOR DAVE
1. Should the type representation be extended (third pointer level, rows behind pointer elements) as one task? It is the common cause of
   BUG-316, 317, 351 and about six recorded bugs.
2. Should a program that main rejects, and that a fix makes compile to a wrong value, block a landing when the cause is an open bug?
3. May I change `check-compile-scaling.py` to a blocking wait, add an output limit to `chk.sh`, and
   let `runall.py` clean up after a run that is stopped?

Answered on 2026-12-30, yes to all three: see `progress.md`.
