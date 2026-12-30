BLOCKING (second look, a59f0709 against 2bb515a0; draft, tests go on)

# Second look
All nine findings of the first report are gone. New: S1 `*(*v)++` of `T ***v` accepted and wrong; S2 `*q = *v` of `T ***` slower; S3 conditions on elements of `int ***` rejected.

---- first report ----

BLOCKING

Review of types2b, third version: b0c267ae (`tyr`) against 2bb515a0 (`tyo`) and clang (-std=gnu99 -fsigned-char). Findings 1 to 8 block, and 9 by the letter of rule 2. Findings A and B and
1 to 4 of the earlier reviews are gone. Ordinary programs with one and two pointer levels and no rows had no regression in 1200 random programs.

The parent tree was being rebuilt from 16:10 to 16:13. Every comparison that had run by then was repeated after 16:13 on a private copy of the rebuilt parent
(its tools are byte-equal to the tree's). All results below come from that copy, and the programs shown give the same with and without the peephole pass.

Each program needs `<stdint.h>`, `<stdio.h>` and `#define P(x) printf("%d ", (int)(x))`.

## 1. BLOCKING (4): an inlined call with a `void *` argument reads an uninitialised field, and the code depends on it

    int o[4] = { 5, 6, 7, 8 };
    static inline int f(int *p) { return *p + p[1]; }
    int main(void) { void *v = o; int i, s = 0; for (i = 0; i < 9; i++) s += f(v); P(s); return 0; }

- `MALLOC_PERTURB_=0, 1, 255` give one output file, `85, 170` another. The second loads `*p` and `p[1]` through a computed address and is longer. trowinl.c of the
  commit also has two outputs. The parent rejects the program above (`MIR emission is required`).
- Traced with MemorySanitizer (also on tests/trowinl.c): mir_clone_inline_expr() builds the new AST_CAST with ast_new(), which does not set
  `pointee_volatile_mask`. mir_lower_simple_unary_chain() stores it and mir_unary_is_representation_identity() (dcc_mir.c:10370) branches on it.
- Proof: with the field set to 0 in ast_new() (private copy) all five runs give the same file.
- textunu.c has a report too (mir_match_volatile_parameter_schedule()), but the parent has the same one.

## 2. BLOCKING (2): an inlined parameter with three levels loses them again

    char t[4] = "abc"; char *a[4] = { t, t + 1, t + 2, 0 }; char **b[2] = { a, a + 1 };
    static inline char **f(char ***x, int n) { return x[n] + 1; }
    int main(void) { void *v = b; P(f(v, 1) - a); return 0; }
    clang 2    parent DCC-E1002    head 1

- Also `&x[0][n]`, `(n ? *x : x[1]) + 1` and `*x += n`, for char, int32_t and struct (12 programs of 1092). With a `char ***` argument both trees are wrong, also for
  `*x + 1` and `sizeof **x`; without `inline` the head is right. 198 programs of the matrix are wrong on both for this reason.
- Traced: mir_clone_inline_expr() copies the levels and the ctype of a node only `if (src->row_ndims != 0)`. Proof: with `|| src->ctype != 0 || src->levels != 0`
  all 1092 programs are right.

## 3. BLOCKING (1 and 2): a pointer with three levels over rows steps by the size of an element of the row

    typedef int32_t row[3]; row a[2]; row *r[3] = { a, a + 1, a }; row **s[2] = { r, r + 1 }; row ***x = s;
    int main(void) { P((char *)(*x + 1) - (char *)*x == sizeof(char *)); return 0; }
    clang 1    parent 1    head 0 (4 bytes)

- With `char` rows `*x + 1 - *x` is 2 on the head, 1 on the parent. Global, parameter and (char rows) member; a local is rejected by the parent and wrong on the head.
- The same fault for the elements of `row **t[3]`: with int32_t rows, `*(*(t + 1) + 1) == a + 2` after `t[1] = r + 1` is DCC-E1002 on the parent and 0 on the head.
  Also through `*&t[1]`, `*&s.m`, `(&s.m)[0]`, `*(w + 2)` and `*w + 2`.
- Traced: mir_deep_step() returns the old step if the node has a ctype. Proof: with "2 if the ctype points to a pointer" before that test, and the change of finding 2,
  the 24 wrong programs with new or changed results in h3.py are right, and in random programs with rows 18 more are right and none is worse.
- `&x[0][1] - *x` of the same x is right on the parent and rejected on the head (DCC-E1002). The change above does not cure this; not traced.

## 4. BLOCKING (1): a cast of `**x` of a `row **x` is rejected

    typedef int16_t row[3]; row a[8]; row *r[4] = { a, &a[1], &a[2], &a[3] };
    int f(row **x) { return (int)((char *)**x - (char *)a); }
    int main(void) { P(f(&r[3])); return 0; }
    clang 18    parent 18    head DCC-E1002

- Also `(char *)x[0][0]`, `*(char *)**x`, `(int16_t *)**x`. x global or a parameter, rows of char, int16_t, int32_t: 96 programs right on the parent, all rejected.
  `(char *)*x[0]` is accepted. `(char *)a[1]` and `(char *)*a` are rejected on both, which looks like the same gap; I did not trace it.

## 5. BLOCKING (1): `f(**v)` of an `int32_t ***v` is rejected

    int32_t o[3], *b[2] = { o + 1, o + 2 }, **c[2] = { b, b + 1 }, ***v = c;
    int f(int32_t *p) { return (int)(p - o); }
    int main(void) { P(f(**v)); P(f(*v[1])); return 0; }
    clang 1 2    parent 1 2    head DCC-E1002

- The parent loads four bytes and passes the low word, which is the pointer. 98 programs with `**v`, `*v[1]`, `v[0][0]`, `v[1][0]`, `(char *)**v` and seven pairs of
  values (0, addresses with a low byte of 0, 0xFFFE and 1 among them): all right on the parent, all rejected on the head. `v[0][1]` is wrong on the parent.
- Cause: mir_check_deep_access(), by design. The advice of the message works.
- `(void)**v;` and `**v;` are rejected now as well. Harmless on the parent; I count them here only by the letter.

## 6. BLOCKING (1): `*&` of a scalar compound literal is rejected

    int main(void) { P(*&(int16_t){ 5 }); return 0; }
    clang 5    parent 5    head DCC-E1002

- int, char, uint8_t, int32_t, float, _Bool, `char *` and `int *`; as a value, a condition, in an assignment, and `*&(int16_t){5} = 7`. 84 programs right on the parent.
  Arrays and structs are right on the head.
- Cause, from reading: commit 3 returns the literal itself in p_unary_operand(), and `(int16_t){5}` as a value is not supported in those places on either tree.

## 7. BLOCKING (1): four levels

    int32_t o[3], *b[2] = { o + 1, o + 2 }, **c[2] = { b, b + 1 }, ***d[1] = { c }, ****w = d;
    int main(void) { int32_t **r = **w; P(r[1] - o); return 0; }
    clang 2    parent 2    head DCC-E1002

- For int32_t targets, also `*w[0]`; right on the parent for null and other values. It is the very copy that the message asks for.
- `**w + 2 - **w` of char, int16_t and int32_t is right on the parent and rejected, also `*s.m + 2 - *s.m` of a member, a call or an array element of type `void ***`.
- Cause: as in 5, and for the difference mir_deep_step() with a value that is no pointer. From reading.

## 8. BLOCKING (1): `void **(*pt)[2]`

    char o[3]; void *b[2] = { o + 1, o + 2 }, **c[2] = { b, b + 1 }; void **(*pt)[2] = &c;
    int main(void) { void **t; t = **pt; P(t[1] == o + 2); return 0; }
    clang 1    parent 1    head DCC-E0920 (incompatible integer to pointer assignment)

- Also `*pt[0]` and `pt[0][0]`. Not with char, int16_t, int32_t or a struct in place of void. Not traced.

## 9. BLOCKING by the letter (2): a pointer minus a call, then another step

    typedef int16_t row[3]; row a[8]; row *r[4] = { a, a + 1, a + 2, a + 3 }; int one(void) { return 1; }
    int main(void) { row **p = &r[1]; P((p - one()) + 2 == &r[2]); return 0; }
    clang 1    parent DCC-E1002    head 0

- Old, and not about rows: `int16_t *p = a + 1; (p - one()) + 4 == a + 4` is 0 on both, also with `strlen()`. `p + one() + 2` and `p - k + 2` are right.
  I found no entry in compiler-bugs.md. The parent rejects the program above only because of the declaration `row **p` in a block.
- Cause, from reading: ast_pointer_expr_type() gives up on `p - call`, because ast_index_subscript_supported() does not accept a call. Not proved.

## Not blocking (wrong or rejected on both)

- `++t[1]`, `t[1] += k`, `t[1]++` of `char **t[3]` and `int32_t **t[3]` (also a member array) step by an element. Two levels in an ordinary array: worth an entry.
- `*(t + 1) + 1`, `*&s.m + 1`, `(&s.m)[0] + 1` of `char **` elements and members step by one byte.
- `*fp() + 1`, `*s.h(k) + 1` of pointers to functions with a result `char ***`; `**pt + 1` of `char **(*pt)[4]`; `*(c + 1) + 1` of an array `char **c[4]`.
- `(*&fp)(3)` of a function pointer prints nothing.

## Tested

Programs against clang on both trees, about 45000 in all; at most 6 processes.
- The matrices of the author: c3, run, run2, rp4, m, r3, r4, f1, fastq, and five parts of dl (2000 programs): no regression apart from the excused `!**v` of c3.
  In run.py `++**v` and `**v += 1` of `char ***` change too; the parent changes one byte there, so it is wrong at a carry.
- Random typed expressions (gen.py, own): 20 runs of 300, 9 base types, 1 to 4 levels, with and without rows, 11 kinds of storage, inlined and plain calls, casts,
  `?:`, commas, changes and stores; 600 of them without peephole. Without rows and with up to two levels: 1200 programs, no difference except one repair.
- Own matrices: inlined parameters (1092 and 1144), `row ***` (260), 40 spellings of a `row **` or `T **` (6824), `?:` and commas (1840), rows as values and arguments
  (5643), three levels in ordinary code (1974), as arguments (2700), from 40 sources (8196), four levels (750).
- Global and static initializers over rows, members, strings, casts (1372): no regression, 466 repaired. One apparent new wrong value is only the layout of the host.
- Pointers that take the address of an array in 34 spellings and 3 scopes, `*&` of variable-length arrays, array typedefs as parameters in 10 forms of definition and
  prototype, jmp_buf in 13 places (938): finding 6 only.
- BUG-389: 364 programs, strcpy to memcmp, user functions, function pointers, 0 to 30 `if` before and after, in and out of a loop, with and without peephole: right.
- Corpus: 1457 files, plain, -g, `-c -fno-narrow`, -bank-api. 1206 compile on both. The code differs only in tarrcast, tcondarg, tdeclist, tgdeclst, tszrow, ttdstr, and
  tfpdecl with -g. tstdc differed with -bank-api only; it uses `__TIME__`.
- Cycles: about 2900 programs, 135 of them ordinary loops and steps over rows. No slower program where the parent steps right. Those I reduced step by the right size now.
- Compile time and memory: 32 shapes at 200 to 800 items, 14 up to 3000, 15 shapes of nested type names to depth 150. No growth beyond the parent's.
- MemorySanitizer and address/undefined sanitizers on private copies: 300 random and 300 damaged programs and 1194 files of tests/: finding 1 and the old report only.

## Not checked

runall.py, prepush, check-compile-scaling.py, the known-bugs and diagnostics runners, dccpeep time, correctness of the -g records, -gline output against the parent,
the other parts of dl.py, struct targets with four levels beyond the matrices above, and the interaction of findings 5 to 8 with a possible fix.
