# S6, part 4b: the look-aheads bind their declarations

Parent: 1eec7625 (reviewed and measured against 17b23f56 as c098eeb2, with the same changes to the compiler; the proof, the sanitizers and prepush ran again on the rebased commits). Final code commit: e45b0a61 (branch `s6-lookahead`). Parts B and C of `execute-s6-hidden-names.md`.

**Repair-free compiles go from 94.5% to 97.5%** (part 4 as a whole: from 84.7%). A12, A4 and MX.struct_unary_elide do not occur in the
census any more. Three old faults that gave wrong values are fixed (BUG-373, 374, 378). No test got slower or larger.

## Census (4261 compiles)
| | before part 4 | after 4a | now |
|---|---:|---:|---:|
| repair events | 8930 | 2040 | 520 |
| repair-free compiles | 3609 (84.7%) | 4025 (94.5%) | 4153 (97.5%) |

| Counter | events after 4a | compiles | events now | compiles |
|---|---:|---:|---:|---:|
| A5.ident_type_int | 1044 | 25 | 60 | 3 |
| A10.block_enum_value | 310 | 18 | 310 | 18 |
| A10.block_enum_shadowed | 42 | 9 | 42 | 9 |
| A12.call_result_int | 294 | 11 | 0 | 0 |
| A2.deferred_types_binary | 63 | 9 | 3 | 3 |
| A2.base_unresolved | 55 | 9 | 3 | 3 |
| A4.by_form_hidden | 16 | 2 | 0 | 0 |
| MX.struct_unary_elide | 114 | 102 | 0 | 0 |

Data: `reports/ast-coverage-s6l/`. In tests/, the A5 events left are in tanonsz and tlocanon: trees rebuilt for inlining, which find an
anonymous struct by name.

## Commits
| Commit | Subject |
|---|---|
| c5c463e5 | Bind the declarations a narrowing look-ahead reads (BUG-373) |
| e68fb8ef | Type the call of an undeclared function when it is built |
| 1dbfb37e | Emit no conversion to a struct type |
| a6a769d8 | Do not narrow an int by a value set outside the analysed text (BUG-374) |
| 94147c43 | Emit a constant that is read after its store to a local byte (BUG-378) |
| e45b0a61 | Keep an int in a byte when its source is an initialized byte or constant |

## Bugs fixed
- BUG-373: an `int` array was narrowed to bytes when its values are a constant that the block declares after it, and an outer constant of the
  same name fits a byte.
- BUG-374: an `int` was narrowed to a byte although its value comes from a name set outside the analysed text. `int e = 700; register int r;
  r = e;` gave 188. The guard read a field that is never set for a local. It also missed `int16_t *p = buf;` read as `p[1]`,
  a `static` of an inner block, a `for` declaration, and an enumerator over 255. Of 680 small programs made for this, 45 were wrong before and none now.
- BUG-378: a constant stored to a byte of a local array and read again, in a function with a loop, was read from a stack slot that nothing
  writes. The pattern for the store skipped the definition of the constant without a look at its other readers.

## Bugs recorded
- BUG-375: the narrowing proof skips the writes that it does not know: `do { r = 300; } while (0);`, a `switch`, a label, a condition, a
  comma, a call. It also keeps what it knew of a name across loops, branches and hidden names, and trusts the size of other names. Main gets 34
  of 49 small programs wrong.
- BUG-376: `a[i]++`, and `a[i] += k` inside an expression, on an array kept in bytes loses a carry over 255.
- BUG-377: `const int b = y % 7;` takes the value of an outer enumerator `y` that a local `y` hides. The constant parser (`dcc_fold.c`) finds
  enumerators by name only. BUG-200 has the same cause, so one fix that knows the order of the declarations can serve both.

- Not in compiler-bugs.md yet, next number BUG-379: `int f(void) { register int r; extern int late; r = late; return r; } int late = 700;`
  stops the compiler with "function has more locals than its frame scan counted", on main too. With the extern in an inner block it now
  compiles. The parked proof repairs both.

## What did not land
The fix of BUG-375, a rework of the narrowing proof, is on the local branch `s6-narrow-proof-parked`. Two reviews found it BLOCKING, so by the
rule it is parked. Each time a few valid programs that main gets right by luck went wrong: a fact kept for another object of the same name, for a
`_Bool`, or past a loop. All findings are fixed on the branch, but nobody has reviewed the last fixes. It changes no existing test, and repairs
about 50 of 300 random programs made for this. Reviews: `s6l-review.md`, `-review2.md`, `-review3.md`.

A program can be right on main because two BUG-375 errors cancel out. In one of 300 random programs this landing repairs one of the two,
so the result is now wrong. Each wrong expression in it is wrong on main too.

## Checks on e45b0a61
| Check | Result |
|---|---|
| Proof | PASS 9/9: gate, comparison with the parent in three forms, fuzz, rows, dead code within the limit of 2 |
| Output against the parent | the existing tests differ only in debug information (tbug305, tflcini) |
| Fuzz | BLK1 182 ok, 18 limit-only; BLK2 189 ok, 11 limit-only; FLT 118 ok, 2 invalid; FRONT 34 ok |
| Sanitizers | PASS, 6036 compiles, no finding |
| Compile scaling | the older workloads take the same time as on the parent, two runs each. New workload `lookahead` (one function with many plain ints, each with a look-ahead of its own): 200 ints 0.30 s before and 0.35 s now, 400 ints 1.61 s and 1.84 s. The growth is the same, 5.3 to 5.5 times from 200 to 400; it is older than this work. The review measured up to 29% more time for hundreds of `register` ints |
| prepush.py | all steps passed |
| Review | NON-BLOCKING ONLY (`reports/s6l-review4.md`), after the narrowing proof was taken out |

## What is left of part 4
- A10: the value of an enumerator of a block is filled in while the tree is built, by its declaration. The result is right and nothing is
  repaired later, but the counter counts it. See the question.
- MX.struct_unary_elide: the counter is at 0, but the pass stays. It is not proved that a deferred arm of `?:` cannot reach it.

## QUESTIONS FOR DAVE
1. Should A10.block_enum_value count as a repair? I suggest to move it to the bookkeeping counters, like M1: the value is set at build time.
2. May the reworked narrowing proof (BUG-375) be the next task, before the type representation? It is wrong code for plain programs, the work
   is almost done, and it needs one more review.
3. BUG-376: may `a[i]++` on an array kept in bytes stop the narrowing? Two tests that are right today get worse, because the narrowing of their
   arrays was never proved. The fix is on the local branch `s6-narrow-elements`, on top of the parked proof. I suggest to take it.

   | Test | cycles | without dccpeep | bytes | without dccpeep |
   |---|---:|---:|---:|---:|
   | tcaslv | 1600394 to 1605905 | 1609621 to 1615966 | 9088 to 10112 | 10240 to 10880 |
   | tqsort | 57243668 to 57246668 | 68023080 to 68025024 | 7808, the same | 8448, the same |
