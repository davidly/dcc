BLOCKING

# Fourth review of bind/b397: 978da5d8..4f764247 against 710e615c

Two changes break programs that are right on the parent: the `T *q = &p` fold (BUG-413) and the refusal to
inline `p[][n]` functions (BUG-410). BUG-402, 403, 408 and 409 survived everything I tried.
Reproducers are in rev1s/v4fin. Output is the same with and without dccpeep.

## BLOCKING

### B9. The `T *q = &p` fold drops the conversion of the argument to the parameter type (4f764247)

After the fold the body reads the argument itself, with the argument's type. The parent was right when the
argument was a variable, because it read through `q` with the type of the parameter.

    static inline int f(unsigned char c) { unsigned char *q = &c; return *q > 100; }
    int i = 300;  printf("%d\n", f(i));                                                  /* a1.c */

| | body, argument | clang | parent | branch |
|---|---|---|---|---|
| a1.c | `unsigned char`: `*q > 100`, int 300 | 0 | 0 | **1** |
| a9.c | `_Bool`: `*q + 1`, int 50 | 2 | 2 | **51** |
| d4.c | `signed char`: `-(long)*q`, int 300 | -44 | -44 | **-300** |
| a3.c | `long`: `sizeof *q == sizeof(long)`, int 3 | 1 | 1 | **0** |

It needs only an argument type that differs from the parameter type. An `int` or `unsigned` parameter fails
too, with a `long` argument or one of the other signedness (`return (L)*q - (L)r;`).
Of 1408 programs (22 bodies, 8 parameter types, 8 argument types) 158 are right on the parent and wrong on
the branch. None of them has equal types. A constant argument (`f(300)`) was rejected by the parent and now
gives the same wrong values.

Without the pointer, `return c > 100;`, both trees are wrong (a2.c: clang 0, both 1). This old bug is not
recorded; the fold moves more programs into it.

### B10. The fold also brings `if`/`return` functions into BUG-372 (4f764247)

Here the types are equal; the result is what stays unconverted.

    static inline unsigned f(unsigned p) { unsigned *q = &p; if (*q > 3) return *q; return 1; }
    printf("%ld\n", (long)f(40000u));          /* e2.c: clang 40000, parent 40000, branch -25536 */

a4.c, `unsigned long` parameter and `long` result: `f(70000)` gives 4464, clang 70000. The parent's program
prints nothing at all.

**Fix for B9 and B10:** do not fold; refuse to inline, as for every other `&p`. Bodies that the fold does not
take, such as `return q[0];`, become real calls and were right for all types. To keep the fold, first convert each
substituted argument to the parameter type (this also repairs a2.c) and fix BUG-372. A fold limited to
16-bit parameters is not enough.

### B11. Functions with `p[][n]` are now real calls, and there `p + 1` and `sizeof p[0]` are wrong (89e8612d)

| | `static inline int f(int n, int p[][n])` | clang | parent | branch |
|---|---|---|---|---|
| c1.c | `return sizeof p[0] / sizeof(int);`, `f(3, a)` | 3 | 3 | **1** |
| c2.c | `return g((int *)(p + 1));` | 4 | 4 | **2** |
| c3.c | `return g(n, p + 1, 1);` | 8 | 8 | **6** |

33 programs of the matrix in section "What ran" regress this way. Cause: a real function with a run-time row
length steps by one element, and sees a row of one element. That is an old bug, wrong in both trees and not
in compiler-bugs.md: c4.c (not inline) gives 11 for 33, and e1.c (`p++`, `*(*(p + 1) + 1)`) gives `3 4` for
`5 8`. Only `p[i][j]` is right.

**Fix:** use the run-time row length in `p + i`, `p++` and `sizeof p[0]`, or reject these forms.
Going back to inlining would bring BUG-410 back.

## NOTE: old, unchanged from the parent or still wrong

- **N11.** An argument substituted into an inlined body is not converted to the parameter type (a2.c, above).
- **N12.** `p + i`, `p++`, `*p`, `sizeof p[0]` with a run-time row length (c4.c, e1.c, above).
- **N13.** `R p[][n]` with `typedef int R[3]`: `p[1][1][2]` is 8 on the branch, 0 on the parent, clang 12 (e3.c).
  The direct form `int p[][n][3]` is rejected with E0601; this one should be too.
- **N14.** `*p[1]` with `p[][n]` is E1002 in both (e4.c).
- Also E1104 in both, with a function pointer typedef: `F1 (p) = fn;` (BUG-412), and not in its text:
  `F1 (**p);`, `typedef F1 (TA[2]);`, member `F1 (m);`.

## What ran

| set | programs | result on the branch |
|---|---|---|
| gi.py: 56 inline bodies x 8 types, `static` and `static inline` | 894 | B9, B10; otherwise right |
| gi2.py: argument types, side effects, structs, nesting, shadowing, volatile | 1579 | B9 |
| gf.py, gf2.py: function pointer typedefs, 42 declarators x 3 uses | 6048 + 144 | no wrong value, no regression; 1967 better |
| gv.py: VLA of array typedefs | 1200 | no wrong value; `v[n][n]`, `v[2][n]` rejected by both |
| gv.py: `p[][n]` functions | 1056 | B11, N12, N13 |
| gh.py: random `++*(c ? a : b)`, `*(T *)(p = q)` | 3378 | all right; the parent gets 962 wrong |
| earlier sets: h1x, h2x, h3x, mp, r1, r2, r3, mat, i1, hw3, hw3f, v3h | about 15900 | no regression; the rest host artefacts |
| t3 | 1500 | no regression; rejected by both falls from 236 to 46 |

- **Inline fold:** each argument with a side effect was evaluated once. Shadowed names, `static` locals, writes
  through `q`, `q = &r`, casts of `q`, struct parameters, `&&`, `?:` and nested inline calls were right.
- **t3:** 5 newly accepted programs differ from clang. All five contain a form of `t += (t++, e) ? 1 : 2`, which is undefined.
- **perf_baselines.csv:** no existing row goes up. tinlcap1, tvla and tnaralia go down.
- **Compile time:** the new walks are linear in the body. I did not run the scaling script again.
- **Not done:** the repository's suite, prepush.py, MIR text tests, `-g`.

## Z80 code (v4/z.c, after dccpeep; T states counted by hand)

The fold saves nothing for `sq(x)`: `*z * *z + 1` is a `__mulu` call plus `inc hl` either way. Its gain is only
the call itself, so refusing it costs little.

1. `(*(c ? &a : &b))++` with the old value used. After the join there are 13 bytes, 96 T. This does the same in
   9 bytes, 56 T: `ld e,(hl) / inc hl / ld d,(hl) / inc de / ld (hl),d / dec hl / ld (hl),e / dec de / ex de,hl`.
2. `++*(c ? &ca : &cb)` with `char`, value unused: sign extension and a 16-bit add, 14 instructions.
   `inc (hl)` is enough.
3. `++*(c ? &la : &lb)` with `long`: loads and stores all four bytes and keeps the address in a frame. Use the chain
   that `int` already has: `inc (hl) / jr nz,done / inc hl / inc (hl) / jr nz,done / ...`; no frame needed.
4. `++*(c ? p : q)` with `int`: four `dec sp` reserve a frame that is never used, and `jp nz,L18` could be `jr`.
