BLOCKING

# Fifth review of bind/b397: 4f764247..df821d10 (parent 710e615c)

Three groups of programs are right on the parent and rejected (B12) or wrong (B13, B14) on the branch.
B13 and B14 are old bugs that the `T *q = &p` fold of 4f764247 now reaches; 3c439002 converts most results, but
not these. B9-B11 and N11-N14 are fixed. Reproducers are in rev1s/v5fin. Output is the same with and without
dccpeep.

## BLOCKING

### B12. A function that changes n is rejected when it uses a row `p[i]` as a value (df821d10; tp1.c)

    static I f(I n, I p[][n]) { I *q = p[1] + 2; I r = *q; while (n-- > 0) r++; return r; }

| clang | parent | branch |
|---|---|---|
| 11 | 11 | `error DCC-E0001: a function that changes the length of a row may use it only in 'p[i][j]'` |

- 252 of 1,890 programs in h1.py regress this way.
- Row forms (21): `*p[1]`, `p[1] + k`, `p[1] - 1`, `*(p[1]+2)`, `p[2] - p[1]`, every comparison, `!p[1]`,
  `c ? p[1] : p[2]`, `(o++, p[1])`, a cast, `f(p[1]+1)`, `for (q = p[1]; q < p[2]; q++)`, and others.
- "Changes" that trigger it include harmless ones: a change after the last use (`while (n--)`), `n = n`,
  an `&n` that is only read through, `sizeof(n++)`, `sizeof &n`.
- `p[i][j]` and `&p[1][2]` are still accepted (tp1ok.c).

Cause: `ast_runtime_value` makes a step of `p[i]` and sets `row_length_read`. The parent lowered it by the index
path. The check knows neither the order of use and change nor unevaluated operands.

**Fix:** copy n into a hidden local at entry when a function both changes it and uses rows. This also fixes
BUG-416 and removes the diagnostic. At the least, keep the index path for `p[i]` in such functions and ignore
changes inside `sizeof`.

### B13. The result of an inlined `if`/`return` function is not converted to `_Bool` (y4.c, w2.c)

    static inline signed char c(signed char a) { signed char *q = &a; if (*q < 2) return 0; return *q; }
    _Bool z = c(7); printf("%d\n", z);                       /* clang 1, parent 1, branch 7 */

The parent made a real call here. With a plain `int` parameter and no `&a` both trees give 7 (y6.c, old, a very
ordinary program). `return f(7);` in a `_Bool` function fails the same way (w2.c, b2.c). `?:` bodies, a `long` or
`_Bool` result, and an explicit cast `(_Bool)c(7)` are right.

Cause, from reading the source: `mir_lower_conversion` returns the value unchanged when its definition has type 0,
which the merged value of an `if`/`return` body appears to have. **Fix (not tried):** give that merged value the
type of the function.

### B14. After a comma, `sizeof x + b` is widened as a signed value (y5.c)

    signed char b = -6; long g5;
    static inline long f(long a) { long *q = &a; g5 = *q; return sizeof(short) + b; }
    long l = f(7L); printf("%ld\n", l);                      /* parent 65532, branch -4 */

65532 is right for a 16-bit `size_t`; the host's -4 is an artefact. The fold inlines the body as
`(g5 = a, sizeof(short) + b)`. The bug itself is older: `return (g = 1, sizeof(long) + b);` in an ordinary
function gives -2 for 65534 in both trees (y2.c). `(U)` operands are right (x2.c).
**Fix:** let the comma keep the unsigned type of its right operand.

For B13 and B14, not folding `&p` (the fix proposed for B9) also removes the regression, but leaves the old bugs.

## NOTES (wrong before, still wrong)

### N16. A local of an inlined function is read with the type of an earlier call (n16.c)

    static inline unsigned f0(int a) { unsigned t = 60000u; return 1 + (g5 ? (long)t : 9L); }
    static inline long f1(int a, const signed char b) { if (b > 2) return 4; return b; }
    if (f1(1, g2)) printf("a\n");  x = f0(2);                /* clang 60001, both trees 97 */

Cause: the plan for `f1` records temporary slot 1 as `signed char`. The local `t` then takes the slot with
`tmp->type = ...inline_local_type`, but the MIR table of declared types is not told.

**Fix, tried in a scratch copy:** call `mir_note_declared_symbol(tmp)` after that line in
`mir_emit_inline_local_temp` (dcc_mir.c) and in its twin in dcc_ast_capture.c (about line 608). n16.c, n16f.c and
v4.c are then right, with and without peep. I did not run the suite on it, or test whether one of the two is enough.

## Clean

- **Conversions:** 10,128 programs (12 parameter types, 9 result types, 46 argument forms). 2,448 were wrong on
  the parent and are right now, 29 were rejected and are right now. The remaining differences are undefined
  behaviour or host `int` width.
- **Random inlined functions:** 3,600 programs, no regression seen. 217 differ from clang; compared with the same
  program using real calls only 6 still differ: 3 undefined K&R calls, and B13, B14 and N16 in their old form.
  This set did not hit the folded forms of B13 and B14; I found those by hand.
- **Rows:** 1,835 programs (12 element types, 11 types of n, 20 bodies, ANSI and K&R) are right. The parent rejects
  all of them. Shadowed n or p, a member or label called n, and changes to other parameters do not trigger the
  diagnostic falsely.
- **Node marks (read only):** `runtime_param` is an index, so regrowth is harmless, and parameters are not popped.
  Clones drop `runtime_row`, and functions with such rows are not inlined. I found no stale read.
- **Suite kernels:** of 53 tests that use `inline` or `[][n]`, 51 have the same size and cycles, tinlcap1 is
  149 cycles faster, and a1 has the same size (cycles not measured).
- **v4fin reproducers:** the remaining differences (d1, d2, d3) are host `int` width.
  e3, `R p[][n]` with an array typedef, was wrong on the parent and is now rejected.
- **Compile time:** 20 shapes, sizes 50 to 800 (sc5.py). No new quadratic growth. Nested `?:` over rows grows about
  3.7 times per doubling, and so does the same code with `p[][3]` (0.12 s against 0.11 s at 100 levels).
  The parent needed over 25 s for an inlined function with 50 `if`/`return` pairs; the branch takes 0.06 s.

## Faster or smaller Z80

1. `p[1]` calls `__mulu` with HL = 1 (q1.c, `h`). Load n directly; for p[2], p[4] use `add hl,hl`, as `p + 2` does.
2. `for (i...) *p[i]` calls `__mulu` in every pass (q1.c, `k`). A row pointer stepped by 2n bytes avoids it.
3. `q != p[2]` computes p[2] in every pass although n and p do not change. Keep the end pointer in a local.
4. In `k`, the byte counter goes through a second frame slot: about 10 instructions where `inc (ix-3)` does.
5. `long + 1`: `inc hl; ld a,h; or l; jr nz,$+3; inc de` replaces the push/pop add with carry (nopeep code).
6. A constant long arm of `?:` is stored twice in a row, 18 bytes and about 96 cycles (nopeep code; I did not check
   whether the optimizer removes it).
7. `(unsigned char)x == 7` is a 16-bit subtraction; `ld a,(hl); cp 7` is enough (q2.c, `k`).
