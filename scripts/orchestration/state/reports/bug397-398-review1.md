BLOCKING

Review of 710e615c..d21839d4. Sources of the minimal programs: `rev1s/fin/`.
"rejected" = the compiler stops. Results are the same with and without dccpeep unless noted.

| Commit | Result |
|---|---|
| BUG-397 | clean: the deleted rule never fired outside a function with a VLA |
| BUG-398 | the scan is right; it exposes one old inliner bug (B3) |
| BUG-332 | BLOCKING: B1 and B2 (rejects programs the parent compiled right), B4 to B7 (rejected before, wrong value now) |
| BUG-400 | clean |

# Blocking: valid programs the parent compiled right

## B1. A cast of the sum of a row of a 3-D (or deeper) VLA is rejected (BUG-332)

fin/f1.c

    int16_t v[n][2][3];
    memset(v, 1, 48);
    memset((char *)(*(v + 1) + 1), 0, 6);
    printf("%d %d %d\n", v[1][0][2], v[1][1][0], v[2][0][0]);

branch: `DCC-E1002 unsupported expression statement near 'memset'`; parent `257 0 257`; clang `257 0 257`.

Every element type tried fails. Also: `(int16_t *)(*(v+1)+i)` as an argument,
`(*(int16_t (*)[3])(*(v+1)+i))[1]`, `(char *)(*(v+1)+1) - (char *)v`, `(void *)(...) == (void *)v`.
Without the cast it works.

Cause (confirmed by a trial): `ast_pointer_expr_type()`, `case AST_CAST`, dcc_ast_classify.c:1548,
`if (no_deref && !ast_row_is_object(n->a)) return 0;`. The sum of a row that still has 2 dimensions has
no_deref set but is no row object. Adding `&& n->a->row_ndims == 0` to the condition brought all but 4 of the
regressed random programs back, with no new wrong value in those 59 programs or in the 124 of `z6`.
It is a trial, not a tested fix. Fixed 3-D arrays have the same gap in both trees, so the same line may mend them.

## B2. Rows through `?:` and `&*` (BUG-332); still rejected with the trial change

fin/f2.c

    typedef int16_t (*F)(int16_t);
    F v[n][3];
    printf("%d\n", (*(z ? &*((*v + 1) + z) : *v + i))(5));

branch: E1002; parent `5`; clang `5`. The fixed array is rejected in both trees (related to BUG-395).
Three more, not reduced: `r2/r01054.c`, `r2/r05976.c`, `r2/r06678.c`
(`&*` or `&..[0]` of a `?:` of rows plus a number, 3-D and 4-D).

# Blocking: rejected by the parent, wrong value now

B3 to B6 have an older root cause, which the parent shows in a simpler program. B7 is wrong only for VLAs.
I found none of them in compiler-bugs.md.

## B3. Member of a struct result in an inlined function (exposed by BUG-398)

fin/f5a.c

    struct B { int m; char a[3]; };
    static struct B f(int x) { struct B b = { 0, { 1, 2, 3 } }; b.m = x; return b; }
    static inline int r(int x) { return (f)(x).m; }
    int main(void) { printf("%d\n", r(4)); return 0; }

branch `-2044`; parent: fatal "function has more locals than its frame scan counted"; clang `4`.
Older form, `f(x).m`: `-2044` in BOTH trees (f5b.c). With a larger struct (`int a[8]`) nothing is printed
(f5e.c); other variants print garbage without end. Right without `inline`. Likely cause, not confirmed: the
hidden `#sret` object of the callee gets no room in the caller's frame. The plain form is ordinary C, so this
one matters most.

## B4. `++*(c ? p : q);` loses the update

fin/f6.c: `int16_t v[n][3]; ++*(z ? v[1] + 1 : *(v + i) + 1);` with z 0 and i 2, then `v[2][1]`

branch `7`; parent: E1002; clang `8`. Older form in BOTH trees (f6p.c):

    int a = 1, b = 2; ++*(z ? &a : &b); printf("%d %d\n", a, b);      /* z == 0 */

both `1 2`; clang `1 3`. It needs a step by 1 (`++`, `--`, `+= 1`) of a 1- or 2-byte object whose result is
not used. `+= 5`, a used result, `long`, and `(c ? p : q)->x++` are right.

## B5. `*(T *)(p = e)` reads the wrong address

fin/f3.c: `_Bool v[n][3], *p; *(_Bool *)(p = *(v + 2))`. The parent gives E0920; the branch accepts it. With
these values the branch happens to print the right `1`; random programs of run 1 got wrong values.
Older form in BOTH trees (f3p.c):

    int v[4] = { 0, 3, 6, 9 }, *p; printf("%d\n", *(int *)(p = v + 2));

both `963`; clang `6`. Also `p += 2` and `++p`. It needs a cast to the type p already has.

## B6. Difference of byte pointers widened as unsigned

fin/f4.c: `int8_t v[n][3]; (long)((&(&v[i])[0][1]) - ((i ? v : v)[1] + 2))`

branch `65535`; parent: E1002; clang `-1`. Older form in both trees, fixed arrays too: `v[1] - (i ? v : v)[2]`.

## B7. A row sum behind a comma steps by the wrong size (BUG-332)

fin/f7.c

    S4 *v[n][3];                          /* v[k/3][k%3] = z + k, z[k].a = k */
    printf("%d\n", ((i, *v + 1) + 1)[0]->a);

branch `3`; parent: E1002; clang `2`. Elements that point to structs; also `1 + (i, *v + 1)` and
`(i, *v + 1) - 1`. With struct elements: `(&*((i, *v + 1) + -1)) + i`. `int16_t`, `int32_t`, `int8_t` and
`(i, *v) + 1` are right, and the FIXED array is right. In the form `Sp *q = (i, *v + 1) + 1;` the parent is
wrong too. Compare BUG-340.

# Non-blocking: both trees

* N1. Exponential compile time, about 4 times per nested level: `f(f(...f(k).m...).m).m` with a struct result.
  8 levels 0.02 s, 10 levels 0.2 s, 12 levels 3 to 4 s, 14 levels more than 40 s, in both trees, with `(f)` or
  `f` (f8p.c).
* N2. `(char *)(&v + 1) - (char *)v` for a VLA gives one element, not the whole array.
* N3. `(0, (*(&v[1])[c]))[u] = v[0][1][0]` with pointer elements stores a wrong value. Fixed array: both trees.
  VLA: the parent rejects it and the branch is wrong, so by the letter this is blocking as well (r2/r01675.c).
* N4. Rejected in both: `*(int32_t *)(*v + 1)` (3-D VLA); casts of `v[1] + 1` of a 3-D array, VLA or fixed;
  `v[1]->x` and `(*(v+1))->z` with `struct S v[n][2]`; `(**v)(4)` with a 1-D VLA of function pointers;
  `((struct B)(g)(3)).m`; `((struct I)(f)(3).i).q`; `return (void)(f)(3).m;`; `T (f) = 3;`;
  `int16_t (*p)[n][3]` (E0401); `first((int16_t *)(&*((i ? v[i-1] : *v) + 1)))`.
* N5. 12 of the 1049 pointer-array programs that ran (g1/p0084.c, p0168.c, p0346.c, ...) are wrong in both trees.
  Not reduced.
* N6. Frame: a local function pointer that hides a struct function of the same name now reserves an unused
  result: `struct B (*f)(int); f = h; return (f)(x).m;` goes from 12 to 20 bytes. Without the parentheses it was
  20 already.

# What was covered

Programs ran on both trees, with and without dccpeep, against clang with ASan and UBSan.

| Set | Programs | Result |
|---|---|---|
| BUG-332 matrix: 20 element types, 1-D to 3-D | 5200 single | 15 regressions, all B1; 2272 better than the parent |
| BUG-332 random expressions, run 1 | 4000 | B1, B2, and wrong values of the kinds B5, B6 |
| BUG-332 random expressions, run 2 | 9000 | 24 regressions (B1, B2); 6 rejected to wrong (B4, B6, B7, N3); 4280 better than the parent |
| By hand: VLA rows, scopes, shadowing, goto, inlining | 54, split into 356 | no further regression |
| By hand: BUG-397 | 16, split into 168 | no regression |
| By hand: BUG-398 | 9, split into 113, and about 50 statements | B3 only |
| BUG-398 random statements: declarations, heads, switch, VLA bounds, `(((f)))`, comma, `?:` | 1200 | all right (the parent rejects 1199) |
| BUG-397 random: fixed arrays of pointers in parameters, members, statics, externs, compound literals, inline | 1500, of which 1049 ran | no difference between the trees |
| Reductions | several hundred | B1 to B7 |

A few hand-written programs did not compile with clang (a comma in a macro argument). I rewrote those of BUG-398
only in part.

BUG-397: I put the deleted test back as a print. It fired only in functions with a VLA, over tests/*.c, the
hand-written programs, s1, 2500 programs of run 1, and g1 (no hit). Code of tests/*.c without -g is the same in
both trees, except `__TIME__` in tstdc.

BUG-400: 4610 programs with -g and -gline, branch against the branch without this commit (9107 outputs):

* the code is identical (except `__TIME__`) and no record is lost; 10 outputs gain records;
* a counter in the emitter showed every captured record written exactly once; without the fix it reports 336
  lines for tnegidx;
* no `;@dcc-var-end` without its `;@dcc-var` (parent: 7 in tnegidx);
* dccpeep gives the same code for the 8 programs whose records changed. I did not compare it over the others;
* dcc-debug-host accepts tnegidx, tvlarow, tstr, tptrdiff and cobint. It refuses the parent's TNEGIDX.DBG.

Compile time: 12 shapes (nested parentheses, calls, many statements, VLA rows, sums, nested subscripts), sizes 16
to 512. The branch grew no faster than the parent wherever the parent compiles the shape. N1 is the only bad one.
I did not run scripts/check-compile-scaling.py.

Code size: 505 generated programs, 496403 instructions against 496546 in the parent. 45 differ, by -40 to +27. I
did not follow up the larger ones. With -g, tests/tbug310.c now multiplies by constants with `__mulu` where the
parent shifted and added, and divides 8 by 2 at run time. I did not look for the cause.

# Shorter Z80 sequences seen (T states, bytes)

1. VLA allocation: `ld sp,hl / ld hl,0 / add hl,sp`. HL already holds SP. Drop the last two: saves 21 T, 4 bytes,
   if the carry is not read.
2. `v[1][1]`: `ld de,6 / add hl,de / inc hl / inc hl` (33 T, 6 bytes) to `ld de,8 / add hl,de` (21 T, 4 bytes),
   if DE and the carry are dead.
3. Parameters of a function with a VLA are copied to a second home
   (`ld l,(ix+4) / ld h,(ix+5) / ld (ix-8),l / ld (ix-7),h`): 76 T and 12 bytes each, plus 2 bytes of frame.
   Needless when the parameter's own slot can serve.
4. Row address: `ld l,(ix-2) / ld h,(ix-1) / push hl / ... / pop de`. Load DE from (ix-2) after the product
   instead: saves 21 T, 2 bytes, if the slot is not written between.
5. `(f)(x).m`: after the call, `ld hl,4 / add hl,sp / ld sp,hl` (27 T, 5 bytes) is dead when only IX-relative
   loads and `ld sp,ix` follow.
