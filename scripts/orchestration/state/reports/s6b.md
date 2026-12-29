# S6, second part: array lengths from initializers landed, `sizeof` at lowering parked again

Parent: 64c5c93d. Final code commit: 6ee1fc3a (branch `s6-extent`, 13 commits).

## Landed
| Commit | What |
|---|---|
| 98fed631 | BUG-164, BUG-301: every brace group of a struct array is a row; the flattened reading is gone |
| be2d772e | BUG-303: an unbraced string fills the innermost row of a char array of three or more dimensions |
| 027356e8 | BUG-295: a local array takes its omitted length from its initializer |
| e720084e | BUG-304 (`sza.c`): a constant `sizeof` sees the objects of the block being built |
| 607cf56c | BUG-305 (`szb.c`): a tag whose body is parsed again gets its members replaced |
| b2d635ec | BUG-297, BUG-300: a constant `sizeof` uses the expression tree; the old token walk is deleted |
| 421dbbaf | BUG-306 to 308 recorded |
| c32a04ee | BUG-309: a declaration without objects (enum, typedef, static assertion) hides no name |
| 70b92c38 | BUG-310, BUG-313: size of wide strings, `*n` of an array of pointers, `*v` of a VLA |
| 02e7b272 | BUG-311: `sizeof` of an array typedef in a bound keeps the facts of the declaration around it |
| 76bc7115 | BUG-312: trailing comma after a member array without its own braces |
| 4bdc50ab | BUG-314: `sizeof (*e).m` in a bound is a constant |
| 6ee1fc3a | BUG-315 to 318 recorded |

BUG-303 to 318 were found during this work. `tests/too.c` had two tables in the flattened form, which C does not allow; they
got row braces, and the generated code is the same.

## Not landed: `sizeof` settled at lowering (Part 2)
Local branch `s6-sizeof-parked2` (ba9c80af), one commit on top of 6ee1fc3a. It deletes D.sizeof and M3.deferred_sizeof.
The reviews blocked it twice on the same item, so the rule took it out:
1. Review 1: `ast_bind_publish` was thought to guarantee a declaration for every bound name. It does not: the span of a skipped
   declaration (enum, typedef, static assertion) hid the names it mentions, and `sizeof` of such a name became that of an int.
2. Review 2: the fix missed a static assertion that defines a tag
   (`_Static_assert(sizeof(struct Q { int8_t a; }) == 1 && sizeof x == 5, "")`). The new guard then stopped a valid program.

Both are fixed on the branch: only a span that can declare an object may hide a name, and a guard stops the compiler if an
operand still has no declaration. 301 programs of the reviewer give the same results with and without the step. The full
proof and a review of this exact commit are still to be done. One wish of the review: say "undeclared identifier" and not
"internal error" for `{ return sizeof late; int late; }`, which is invalid and accepted today.

The older branch `s6-sizeof-parked` (01ab4709) is superseded, but kept because the step has not landed.

## Census (4261 compiles, M1 pair as bookkeeping)
| | before (d60dccc3) | landed (6ee1fc3a) | with the parked step (measured on f8f9fe2d) |
|---|---:|---:|---:|
| repair events | 82224 | 82304 | 26403 |
| repair-free compiles | 2112 (49.6%) | 2112 (49.6%) | 2390 (56.1%) |
| D.sizeof | 44874 | 44874 | 0 |
| M3.deferred_sizeof | 11027 | 11027 | 0 |

The 80 new events are all `A1.ident_hidden`, in 13 fuzz programs and `tfixptr.c`, which had that counter before: the operand of a
constant `sizeof` is now built as a tree, so its identifiers pass the counter. No repair was added.
Data: `reports/ast-coverage-s6b/`, `reports/ast-coverage-s6b-with-sizeof/`.

What the next steps can give, computed from the census with the parked step (compiles left free when a family is cleared):
| Cleared | repair-free |
|---|---:|
| parked step alone | 56.1% |
| + all M6 (binary types) | 64.6% |
| + all M6 and D (incdec, operand types) | 69.7% |
| + all M6, D and M2 | 83.2% |

## Checks on 6ee1fc3a
| Check | Result |
|---|---|
| Proof | PASS 9/9 |
| Output, tests and extended tests | without `-g` only the 14 new tests and 4 reworded diagnostics differ. With `-g` and `-gline` also `torascop`, `tspanbd`, `ttagbind`, `ttagmem`: duplicate debug records of a tag parsed twice are gone (BUG-305) |
| Output, probes | 167 differ; 152 now match clang, the rest are invalid or unsupported programs, probes without `main`, BUG-306, BUG-315 and the VLA form below |
| Fuzz | BLK1 181 ok, 19 limit-only; BLK2 188 ok, 12 limit-only; FLT 118 ok, 2 invalid; FRONT 34 ok |
| Performance rows | 0 changed, 14 appended |
| Dead code | 102 (limit 103) |
| Sanitizers | PASS, 5912 compiles, no finding |
| Compile scaling | same as the parent, two runs each |
| Review | third round NON-BLOCKING ONLY: 1360 new random programs, none where the parent is right and the branch wrong |

## Remarks of the review, not fixed
- `sizeof *(x+1)` of a multidimensional VLA in a constant expression was rejected and is now 4 instead of the size of the row. The
  run-time form was wrong before.
- `sizeof(!s)` of a struct and `sizeof undeclared(1)` in a constant are accepted now, as at run time.
- Three commits are wrong for a case that a later one of the series repairs; this matters only when bisecting: 98fed631 until
  76bc7115, 027356e8 until 02e7b272, b2d635ec until 70b92c38.

## Older bugs still open
- In `compiler-bugs.md`: BUG-281, 298, 299, 302, 306, 307, 308, 315 to 318. BUG-316 and 317 are wrong code for plain programs.
- Not recorded there yet, reproducers in `~/dcc-plan/repro-s6/review3/`: `sizeof` of `*` of a cast to a row pointer (`ka5.c`), `sizeof *L"abc"` (`ja5.c`),
  arrays of row pointers rejected (`db2.c`), a local typedef of a VLA rejected (`lb.c`), `sizeof` of a static row pointer (`j1.c`, part of BUG-277).

## QUESTIONS FOR DAVE
1. The `sizeof` step was blocked twice for the same cause, now fixed. Is a fresh proof and review of `s6-sizeof-parked2` enough
   to land it? I assumed not without asking, and left it out.
2. BUG-316 and BUG-317 (`*t = &y` and `(*f)(5)` on arrays of pointers) are wrong code in simple programs. Should they come before
   the rest of S6? I would do them first.
