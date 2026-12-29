# The narrowing proof (BUG-375, BUG-376, BUG-379)

Parent: 5ab2f434. Final code commit: 2dc20f64 (branch `s6-narrow-proof`). Dave decided that this goes before the type representation, and that
the rows of tcaslv and tqsort may rise.

dcc keeps a `register int` or a local `int` array in bytes when it can prove that every value fits. The proof was not sound: main gets 34 of 49
small programs made for this wrong. It now counts all writes and holds only if it has met each of them.

## Commits
| Commit | Subject |
|---|---|
| a5ef14e9 | Narrow an int only if every write to it is proved to fit (BUG-375) |
| 2dc20f64 | Do not narrow an array that an expression updates in place (BUG-376) |
| c0ec8261 | Record a loop counter that a goto or a compound literal takes over a byte (BUG-380) |

`src`: 542 lines added, 299 removed.

## Bugs fixed
- BUG-375: a write in a `do`, a `switch`, after a label, in a condition, a comma or a call was skipped, and what was known of a name was kept
  across loops, branches and hidden names. Tests: tnarflow, tnarname, tnarbool, tnaralia.
- BUG-376: `a[i]++`, and `a[i] += k` inside an expression, lost a carry over 255. Test: tnarelem.
- BUG-379: a `register int` that takes a block `extern` defined later in the file stopped the compiler. Test: tlateext.

## Performance rows raised, agreed by Dave
| Test | cycles | without dccpeep | bytes | without dccpeep |
|---|---:|---:|---:|---:|
| tcaslv | 1553505 to 1558963 | 1564107 to 1570452 | 9088 to 9984 | 10240 to 10880 |
| tqsort | 56100092 to 56103044 | 68023080 to 68025024 | 7680, the same | 8448, the same |

`perf_rows.py` has no exception for an agreed row. The proof ran with the final commit as its base for the rows, and a run against main shows that
these two rows are the only ones that rise.

## Reviews
- `s6l-review2.md` and `s6l-review3.md`: BLOCKING on earlier versions; all findings are repaired.
- `s6nar-review.md` (444fea0c): BLOCKING. A fact about a byte lasted although a pointer taken before the declaration of the `int`, or a
  longjmp, changed it. The repair also covers a pointer taken after the block, which was wrong too.
- `s6nar-review2.md` (2806962f): BLOCKING. The rules for counting loops trusted a static or volatile counter that a call or a longjmp changes.
- `s6nar-review3.md` (2dc20f64): NON-BLOCKING. It lists every rule of the proof with the invariant that it relies on and found none broken.

## Bug recorded
- BUG-380: the older proof for the counter of a `for` loop misses a `goto` from behind the loop and a compound literal that writes the counter.
  Main has it too.

## Checks on 2dc20f64
| Check | Result |
|---|---|
| Proof | PASS 9/9; the row step compares with the final commit, see above |
| Output against the parent | only tcaslv, tqsort and the new tests differ |
| Fuzz | BLK1 182 ok, 18 limit-only; BLK2 189 ok, 11 limit-only; FLT 118 ok, 2 invalid; FRONT 34 ok |
| Sanitizers | PASS, 6072 compiles, no finding |
| Census | 520 events, 97.5% repair-free, both unchanged (`reports/ast-coverage-s6nar/`) |
| Prepush | passed |
| Compile scaling | the script shows no change (measured on 444fea0c). One function with 400 `register` ints that depend on 400 byte variables: 0.70 s before and 1.24 s now, with the growth of main. Most of it is the cost of narrowings that main does not make |

## QUESTIONS FOR DAVE
None. The questions 1 and 4 of the final message of part 4 are open: BUG-369 first in the type representation (suggested: yes), and
A10.block_enum_value as a bookkeeping counter (suggested: yes).
