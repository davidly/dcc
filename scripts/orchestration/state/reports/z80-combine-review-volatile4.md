BLOCKING

# Fourth review of z80-combine: 45f08141 (parent 8a70ffed, base d193c4c3, main 710e615c)

R2 (array parameters) is fixed. R3 is fixed for most assignments, with some targets left (R5). The added cast from
8a70ffed makes valid programs fail to compile, and 45f08141 extends that to array parameters (R4).

## Blocking

### R4. Programs are rejected when an inlined function takes the address of its volatile-pointer parameter
Main has this gap: NO. Main compiles the program and prints the right values. Reproducer `v4/am2.c`, run with `am2t.py`:

    static void step(volatile int **pp) { ++*pp; }
    static inline int f(volatile int *p)   { step(&p); return *p; }    /* fails since 8a70ffed */
    static inline int f2(volatile int p[]) { step(&p); return *p; }    /* fails since 45f08141, as it now has a mask */

`dcc: fatal: MIR emission is required`, with no line number. Main and the base print `2 3`, as they should.
It needs `static inline`; the same helper declared only `static` compiles.
Also rejected (`amp.py` compares the four trees): `(&p)[0][1]`, `**(int **)&p`, `*(unsigned *)&p`, and a leading local such
as `int **q = (int **)&p;` or `void *u = &p;`. Accepted: `**&p`, `*(*&p + 1)`, `(*&p)[1]`, `sizeof(&p)`, `p++`, `p += k`.
**I missed this in review3.md**, which said the added cast held. My &p test there used a volatile leading local, which
is never substituted.
Cause (read, not tested by a patch): mir_keep_volatile_param() puts the cast where the parameter stood, so `&p`
becomes `&(cast)`, which has no address. Options: do not wrap directly under `&`, or do not inline a function that
takes the address of such a parameter.

### R5. Assignment through some targets still loses the qualifier
Main has this gap: NO for the access, which main keeps. dcc on main does not know the qualifier either, but its
dccpeep does not join these loads. Main and the base write identical code for `v4/q.c`.
Reproducers `v4/t4.c` (`t4t.py`) and `v4/q2.c`. Reads of the high byte for `*(TARGET = &g) & 1`:

| target | main | base | 8a70ffed | 45f08141 |
|---|---|---|---|---|
| `q[1]`, q is `volatile int **` | 1 | 1 | 0 | 0 |
| `s.p[1]`, `z->p[i]` (array member) | 1 | 1 | 0 | 0 |
| `t[1][1]` (2-D array of pointers) | 1 | 1 | 0 | 0 |
| `*w()` (function result) | 1 | 1 | 0 | 0 |

`*(sel, q)` and `*q++` narrow in the same way in forms5.py. `*++q` is worst: for a long the second read disappears (8 byte
reads -> 4), and for int the read after `+ 1` becomes a step.
In q2.c and q.c these globals are missing from `;@dcc.volatile-global`.
Kept: `p`, `*q`, `*(q + 1)`, `**r`, `s.p`, `z->p`, `t[i]` of a 1-D array, `*&p`, `*(c ? &p : &q)`, `*(q = &p)`.
Cause (read, not tested by a patch):
- mir_keep_assigned_volatile() asks mir_lvalue_type(), which for an AST_INDEX that is not a plain array name falls
  back to node->type. That seems not to be a pointer type here, so the mask is never computed.
- mir_ast_pointer_volatile_mask() shifts once for an array, whatever its number of dimensions.
- It returns 0 for a call, comma, ?:, assignment, ++ and --.
A cheaper safe rule: when the mask of the left side cannot be worked out, treat the value as volatile (mask ~0). That
only costs optimization, but it could change code for programs without volatile, so check that first.
These targets are rare in real code. They are blocking by the definition you gave, not by likely impact.

## Non-blocking: wrong code that main has too
Neither comes from this branch; all four trees give the same wrong values, with and without dccpeep.
- **P1, no volatile needed** (`v4/w2.c`): `void *p; return *(int *)(p = a) + 1;` gives garbage (1733, want 3).
  Also `*(int *)(p = (char *)a) + *a`. Alone, without the `+`, it is right. Worth its own bug.
- **P2** (`v4/n.c`): `static inline int f(int n, int p[][n]) { return p[1][n-1]; }` gives 254, want 13. Without `inline` it
  is right.

## What held
- **Array parameters**: sized, 2-D, 3-D, typedef'd row (`R p[]`, `R p`, `R *p`, `volatile R p[]`), struct, struct rows, K&R,
  prototypes written `[]` against `*` in both directions, `T *volatile p[]`, `volatile T *volatile p[]`, const volatile,
  nested inlining: no access of the base is lost; many that the base merged are now kept.
- **Assignment values**: chained, `(p = a)[1]`, `(p = &s)->m`, rows, `?:` and comma around them, union and struct members,
  typedef'd, static and volatile pointers: no loss.
- **Results against clang**: the 68 programs of cst.py and 50 new ones (cst2.py: array and function parameters, arrays of
  function pointers, assignment values). Apart from R4, P1 and P2 all match; two are rejected by main as well.
- **Code without volatile**: dcc output for 1232 sources under tests/ is the same as at 8a70ffed, apart from the
  version line. 1141 of them have no `volatile`. 219 of the 1232 are rejected by both with the same message (I did
  not use the per-test options). The comparison is with 8a70ffed, not with main, as the branch changes dccpeep.
- **Crashes**: dcc built with ASan and UBSan over 581 sources (my programs, and tests/*.c that use volatile): no report.
- **Compile time**: about 25 % more for functions made only of volatile assignments or array-parameter calls (0.099 ->
  0.123 s at 400), with the same growth. 400 chained assignments take 2.0 -> 2.9 s; that steep growth is in 8a70ffed too.

## Limits
Not run: the repository's test suite, prepush.py, check-compile-scaling.py, debug (-g) output.
No fix was tried for any finding.

## The branch moved during this review
I reviewed 45f08141. tyq was rebased meanwhile to 58e6ec12 (the fix is now d36b285c). dcc_func.c and dcc_mir.c are
the same in both, so R4 and R5 should still apply, but I did not build the new head. "main" here means 710e615c.
The new commits change how VLA rows are handled, so check P2 again there.
