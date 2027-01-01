NON-BLOCKING ONLY

# Third review of bind/b397: 978da5d8 against 710e615c

I found no valid program that is right on the parent and wrong or rejected on the branch, and no crash.
In newly accepted programs the only wrong values come from the open bugs BUG-402 and BUG-403.

## 1. Earlier findings: all fixed

Each ran with and without dccpeep.

| | reproducer | parent | branch | clang |
|---|---|---|---|---|
| B1 | fin/f1.c | `257 0 257` | `257 0 257` | `257 0 257` |
| B2 | fin/f2.c | 5 | 5 | 5 |
| B7 | fin/f7.c | E1002 | 2 | 2 |
| B8 | fin2/g1.c | 1 | 1 | 1 |
| B8 | fin2/g2.c | 5 | 5 | 5 |
| N3 | r2/r01675.c | E1002 | same as clang | 24 lines |

The three unreduced B2 programs (r2/r01054, r05976, r06678) are right too.

## 2. The files left by the previous reviewer

**cmp3.out** compares generated code only. It has one "branch rejects, parent accepts": h1x/b0114.c.
That is not valid C (`(**(w+1)).x` on a `struct S *`) and clang rejects it, so it does not count.

The programs whose code differs had not been run. I ran them all, except s1, s3 and s4 (BUG-398 and BUG-401):

| set | ran | wrong on branch, parent right | wrong on branch, parent rejects |
|---|---|---|---|
| h1, h1x, h2, h2x, h3, h3x, h5, mp | 536 | 0 | 0 |
| mat | 2474 | 0 | 2: host artefacts (`uint16_t` arithmetic in 32-bit int) |
| r1 | 2316 | 0 | 15: 14 host artefacts (pointer or struct size), 1 BUG-403 |
| r2 | 5109 | 0 | 3: two BUG-402, one BUG-403 |
| r3 | 2695 | 0 | 0 |
| i1 | 689 | 0 | 0 |

- **h1x:** no valid program is wrong or rejected on the branch. 189 that the parent got wrong or rejected are
  now right. `w-b0108` to `w-b0110` were only the working directories of the interrupted run.
- **t3** (1500 random programs from tg.py): no regression. 570 are better than on the parent, 660 right in
  both, 236 rejected by both, 19 wrong in both (not reduced), 1 not valid. The other 14 are wrong on the
  branch and rejected by the parent. I reduced them by whole statements (red2.py):

| programs | cause | new? |
|---|---|---|
| t00053, t00364, t01127, t01203, t01375, t01396 | N8 below | no, the parent is wrong too |
| t00341, t00726, t00982 | BUG-402 | known |
| t00520 | BUG-403 | known |
| t01442 | N9 below | no, the parent is wrong too |
| t00385, t00523, t01237 | `t += (t++, e) ? 1 : 2` is undefined | program not valid |

- **t3/ared** is worthless. red.py could delete initialisers and loop steps (`for(0;i<2;i)`), so its results
  read unset memory or never end. Such a program probably caused the 16 GB. I did not use it.

## 3. Hand-written programs

- **hw3** (hw3gen.py): about 170 templates on 6 element types (char, int, long, struct, `int *`, `struct *`),
  1000 valid programs. Branch: 994 right, 6 rejected (one template, N10, the parent too).
  Parent: 456 right, 50 wrong, 494 rejected.
- **The same with `-g` and `-gline`**, half each: 994 right, the same 6 rejected.
- **The same with fixed arrays:** no regression; 59 are better than on the parent.
- **v3h:** 32 programs on scopes, goto, recursion, inline, struct copy, function pointers, float, `_Bool`, 4-D,
  unions and `volatile`. No regression. 28 are right; two are rejected and one is wrong in both trees (N8).
  h29 differs from clang only because 11*6000 exceeds 16 bits.
- **tests/*.c:** the generated code changes only in tcallpar, tinlsret, tvlaadr, tvlaptr and tvlarow.

## Old bugs found, the same in both trees

None of these is in the open list of compiler-bugs.md.

**N8. A VLA whose row is an array typedef gets too little memory, or is rejected.** This is the serious one:
it overwrites other objects without a message. v3fin/h01.c:

    typedef char R[3];
    char g[n][3]; R v[n]; int k;                 /* n == 4 */
    memset(g, 9, 3*n); memset(v, 1, 3*n);
    for (k = 0; k < 3*n; k++) P(((char *)g)[k]);

Parent and branch: eight `1`, then four `9`. clang: twelve `9`. It looks as if n elements are allocated, not
n rows. `v[1][0]` is E1002 in both (h00.c). The manual promises that unsupported VLA forms are "diagnosed,
never miscompiled".

**N9. With a function pointer typedef F, `F (*p);` is not read as `F *p;`.** v3fin/g1.c, g3.c:

    typedef int (*F)(int);  F a[1]; F (*p); a[0] = g; p = a;      /* g(5) is -2 */
    printf("%ld\n", (long)p[0](5));

Parent and branch `65534`, clang `-2`. `(*p)(5)` is E1002 in both. `F *p` is right.

**N10. A `long` constant as the offset of a pointer is E1002:** `*(q + 1L)`, `*(v[1] + 1L)`, `v[1L][1]`, also
for fixed arrays and plain pointers (v3fin/l8.c). clang prints 1. A `long` variable works.

## 4. Z80 code

Where both trees accept a program, size hardly changes: 840 programs, 456 instructions fewer in total, from
-20 to +11 each. This includes programs the parent gets wrong. One growth of +11 that I traced,
`*(w[i][1]+j)` with `char`, is a repair: the parent did not sign-extend.

Possible gains, read after dccpeep (v3fin/z80.c, z80.opt). They concern VLA functions in general, not this
commit:

1. **Loop sum, `s += *(*(v+k)+1)`:** `ld (ix-14),l / ld (ix-13),h / ... / ld c,(ix-14) / ld b,(ix-13)` to
   `ld c,l / ld b,h`. Saves 68 T and 10 bytes, each pass, if the slot is not read again.
2. **Old SP and byte size of a VLA** are stored at (ix-6) and (ix-4) and never read when the function ends with
   `ld sp,ix`. Dropping them saves 59 T, 10 bytes and 38 T, 6 bytes, plus 4 bytes of frame.
3. **`for (p = v; p < v + n; p++)`** computes `n * 8` and `v + n` again in each pass; both are constant there.
4. **Inner loop `q < *p + 4`:** (ix-18) is written and overwritten again before it is read. 38 T and 6 bytes,
   each pass.
5. Still open from review.md: the second `ld hl,0 / add hl,sp` after `ld sp,hl`, parameter copies, and
   `push hl / pop de`.

## 5. Compile time: no pass became quadratic

- **scale3.py**, 16 VLA row shapes, sizes 16 to 512, some to 2048. The parent rejects most of them, so I also
  ran the shapes on fixed arrays. There the two trees take the same time within noise, and the VLA times on
  the branch grow in the same way.
- Nested `?:` of rows takes 4 times longer per doubling (0.2 s at 128 levels), in both trees with fixed
  arrays. Long `+` chains take about 3 times longer per doubling, also in both. Both are old.
- **check-compile-scaling.py:** same ratios in both trees, and the branch is no slower (v3_scal.*).
- By reading: `ast_type_names_elements()` follows only the chain of subscripts, as the code before it did. The
  commit also deletes a recursive pass that ran for each statement.

## Limits

- I did not run the repository's suite or prepush.py.
- BUG-402 and BUG-403 were matched by the form of the expression, not by a trial repair.
- My first run of check-compile-scaling.py was outside cap.sh and used /tmp for a few seconds. It left nothing
  there. The figures above come from a second run under cap.sh.
- For some minutes two batches ran side by side, up to 8 or 9 jobs instead of 6.
