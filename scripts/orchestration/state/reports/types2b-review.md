BLOCKING

The verdict is that of the second look, at 84b80ea8. It holds only by the letter of rule 2: no regression is left, and findings 1 to 4 are fixed. Two old
faults without an entry in compiler-bugs.md are reached by programs that the parent rejects. An entry for each settles it.

# Second look

Head 84b80ea8, parent 4a3fb49f, same tools. The text of the first look (8336965d) follows below, unchanged.

## A. BLOCKING by the letter: a pointer whose only value is `*&t`

    typedef int16_t row[3]; row a[4];
    static inline int f(row **p) { return (int)(*p + 1 - a); }
    int main(void) { row *t[2]; t[0] = a; P(f(*&t)); return 0; }
    clang 1    parent DCC-E1002    head -402 (another value without peephole)

- Also without inlining: `row *t[2], **p = *&t; t[0] = a; P(*p + 1 - a);`.
- With a global `row *t[2]` both trees compile it and both are wrong. Without rows it is wrong on both: `int n[4] = {1,2,3,4};` with
  `static inline int h(int *p) { return *p; }` and `h(*&n)` gives an address.
- `*&t` used directly (`**&t + 1`, `(***&t)[2]`), and the arguments `t`, `&t[0]`, `(&t)[0]`, `tt[0]` and `s.t`, are right: 286 programs, 8 wrong, all with
  `*&t`, one of them new.
- The first look met this in a random program (`callpi` with `(*&t)`) and I did not report it. My mistake.

Cause: the load of `*p` is gone in the MIR report. From reading: mir_named_pointer_has_unique_array_address() takes the only store of `p` for the address of
a whole array, because the address of `*&t` carries flag 1024. The type repair then drops the load, as in finding 1. I did not try a change.

## B. BLOCKING by the letter: the old fault of section 5, first point

    typedef int32_t row[3]; row a[2] = { {1,2,3}, {4,5,6} }; int o = 1;
    int main(void) { static row *q = (row *)a + 1;
      P(**(o ? (o ? (o ? q : q) : (o ? q : q)) : (o ? (o ? q : q) : (o ? q : q)))); return 0; }
    clang 4    parent DCC-E1002    head prints garbage; right without peephole

The first look put it under "Not blocking". By rule 2 that was wrong, because the parent rejects this spelling and no entry names it. With an automatic
`row *q`, or an `int32_t *q` without rows, both trees are equally wrong. It is a fault of the peephole pass or of what it is given; I did not trace it.

## Findings 1 to 4

All are gone, and the programs of the first look are right:
- 1: the 175 programs of the matrix, and random programs with 2 to 5 inlined functions of 1 to 3 parameters (13 parameter types, nested calls, branches, loops,
  `void *` arguments). 1300 programs: 4 wrong, one of which I reduced; it is BUG-372 (`if`/`return` chain, wrong on the parent too), and the other three have the same
  shape. With those `int32_t` bodies cast to int: 1100 programs, 500 of them without peephole, none wrong. 1200 more in spellings meant for the parent: none wrong on the
  head, 707 wrong on the parent, 202 right on both.
- 2: 1500 programs of steps and differences on arrays of one to three dimensions, 10 element types, global, static, local, member and parameter, without rows: none
  wrong on the head, 125 wrong on the parent, no change of cycles where both are right. 1500 programs with arrays of row pointers: 10 wrong, 7 of them the
  third level `&pp` (BUG-323) and 3 of them A.
- 3: `void *` and `const void *` from variables, calls, members, array elements and comma expressions, side effects (evaluated once), written parameters,
  nested inlining, struct, float, `_Bool`, volatile and `**` parameters, K&R definitions, other prototypes, variadic functions, null pointers: all right.
- 4: the 576 programs of casts, and casts with `* const *`, two-dimensional rows, stores and steps through the cast: all right.

## The changes to type names

`sizeof` of `T (*)[N]`, `T (**)[N]`, `T (***)[N]` and `T *[N]`, compound literals, and casts to `T (*)[N][M]`, `T *(*)[N]` and `T **`: right. Old, on both:
- `sizeof(char (*[3])[7])` gives the size of one pointer. No entry found.
- `(*((int (**)(int))v + 1))(6)` calls the wrong address (BUG-317).
- Rejected on both: a declaration `char (**x)[4]`, `va_arg` with row pointers in the form I tried, `***(int ***)w`.

## Corpus, compile time, sanitizers

- 1220 files, plain, -g and `-fno-narrow -c`: 994 compile on both, and the differences are those of the first look plus the new trowslot.c. I did not repeat
  -gline and -c alone.
- Many inlined calls: 800 calls with a `void *` parameter as the argument take 0.23 s and 66 MB (parent 0.06 s and 28 MB, but with wrong code). The same calls with an `int *`
  argument take 0.18 s and 55 MB on both, so this is the cost of the right code and not a new growth.
- A copy of 84b80ea8 with address and undefined-behaviour sanitizers: 1222 generated, hand-written and damaged programs, no report.
- fz.py with new seeds: 2100 programs, none wrong. Programs that cost more cycles: those that I reduced are wrong steps of the parent that happened to give the right
  result. I did not reduce all of them.

Not checked: runall.py, prepush, the known-bugs and diagnostics runners, check-compile-scaling.py, `offsetof` (my program was rejected on both, not followed up).

# First look (8336965d)

Review of types2b: 8336965d (`tyr`) against the parent 4a3fb49f (`typ`) and clang (-std=gnu99 -fsigned-char). Finding 1 is a valid program that is
right on the parent and wrong on the head, and it is easy to hit. Findings 2 to 4 are programs that the parent rejects and the head compiles to a
wrong value; the faults behind them are old, but compiler-bugs.md does not name them. The minimal programs of 1 to 4 are clean in clang with
-fsanitize=address,undefined. They give wrong values with and without the peephole pass.
Each needs `<stdint.h>`, `<stdio.h>` and `#define P(x) printf("%d\n", (int)(x))`.

## 1. BLOCKING, right on the parent: an inlined call with a row parameter breaks other inlined calls of the function

    typedef struct { int x, y; } St;
    St s[2][2] = { {{1,2},{3,4}}, {{5,6},{7,8}} };
    int v[2] = { 7, 8 };
    static inline int f0(St (*p)[2]) { return (*p)[1].y; }
    static inline int f1(int *p) { return *p; }
    int main(void) { P(f1(v)); P(f0(s)); return 0; }
    clang 7 4    parent 7 4    head 1937 4 (an address)

- `f1` has no rows. It is wrong before and after the call of `f0`. The two calls must be in one function and use the same argument slot: with
  `f0(int k, St (*p)[2])` and `f1(int *p)` all is right.
- `return *p;` gives the address. `return p[1];` reads the wrong element, because it steps by the row. `*p`, `p[1]` of `char *`, `(*p)->y` of `St **`
  and `p[1].x` of `St *` are wrong too. `p->x` and `(*p).y` of a `St *` are right.
- Matrix of 175 programs (5 element types, 7 bodies with rows, 5 without): the head is wrong in 98. In 10 of them the parent is right (struct rows).
  In the other 88 the parent gets the call with rows wrong (BUG-299) and the call without rows right; the head has it the other way round.
- Nested inlining with rows only is hit as well: `e(row *p)` returns `(*p)[1]`, `f(row *p, int k)` returns `e(p + k) + e(p)`, and
  `g(row **p)` returns `f(*p, 1) + f(*p + 1, 2) + e(*p)`. `g(&q)` gives 0 instead of 25 (wrong on the parent too).

Cause, traced: mir_give_temp_rows() gives the shared symbol `#itmp0` its rows, and mir_note_declared_symbol() copies them to the table of
declared names. That table has one entry per name for the whole function. It never takes `dim_count` back to 0 (`if (is_new || symbol->dim_count > 0)`),
and mir_give_temp_rows() does not reset `elem_size`. mir_declared_is_pointer_array(`#itmp0`) is then true for every call that uses the slot, and the
type repair (dcc_mir.c, near line 11123) drops the load of `*p`. A reset would not be enough: one entry cannot describe two calls, and the repair
runs after all of them.
Proof: in a private copy I kept the rows of `#itmp` names out of that table (dimensions and element size 0). All 175 programs are then right,
and the eight new tests still give their baselines. I ran no other test of the suite with that copy.

## 2. BLOCKING by the letter: a second step from an array of row pointers that is not a plain name

    typedef int32_t row[3]; row *tt[2][3]; int n = 3;
    int main(void) { row **q = tt[0] + n - 1; P(q - &tt[0][0]); return 0; }
    clang 2    parent DCC-E1002    head 1

- Also `(&t)[0] + 2 - 1` and `(*&t + 1) - t` of `row *t[3]` (0 instead of 1), `*tt + k + k`, and `(1 + &t)[-1] + 2 - 2`.
- Wrong with rows of int32_t, float and structs. Right with rows of two-byte elements and int8_t in the forms I tried. One step is right.
  `t + k + k` and a parameter `row *(*p)[3]` type with scalars (`int32_t *(*p)[3]`, `*p + n + n`) are right.
- The fault is old: `int32_t *t[3]; (*&t + 1) - t` and `int32_t *tt[2][3]; tt[0] + n - 1` have no rows and are equally wrong on both. An entry in
  compiler-bugs.md with these forms would settle it.

Cause, not traced to the line: the second step has the size of the element behind the pointer (4), so the type of the first sum has lost a level.

## 3. BLOCKING by the letter: a `void *` argument of an inlined parameter `row **`

    typedef int16_t row[3]; row a[3] = { {1,2,3}, {4,5,6}, {7,8,9} };
    static inline int f(row **p) { return p[1][1][2]; }
    int main(void) { row *q[2]; void *v = q; q[0] = a; q[1] = a + 1; P(f(v)); return 0; }
    clang 9    parent DCC-E1002    head 0

- Right without `inline`, with `f(q)`, and when the body reads `(*p)[1][2]`. Also wrong with rows of int8_t.
- Old for scalars: `static inline int32_t g(int32_t *p) { return *(p + 1); }` with a `void *` argument gives 0 on both. No entry found.

Likely cause, from reading: mir_clone_inline_expr() puts the argument itself in the place of the parameter if `row_type` and the stride are equal.
For `row **` and `void *` both are 0, so the argument gets no cast although the parameter has a `ctype`. I did not try a change.

## 4. BLOCKING by the letter: a cast to `T (**)[N]` with the row spelled out

    typedef int8_t row[2]; row a[4];
    int f(row *p) { return (int)(p - a); }
    int main(void) { row *t[2]; t[1] = a + 3; P(f(((int8_t (**)[2])t)[1])); return 0; }
    clang 3    parent DCC-E1002    head -970

- With a global `row *t[2]` both compile it and both are wrong. `((row **)t)[1]` is right.
- 576 programs (9 row types, 8 forms): the head is wrong in 228, all of them rejected by the parent. Loads are wrong for int8_t, char and float, and
  for int32_t in the forms with a step or a subscript. `sizeof **` is wrong for int16_t too.
- As the comparison function of a sort: `f(*(char (**)[4])v)` with `f(char (*p)[4])` gives 0 on both.

Cause, traced as far as this: parse_type_name_dimensions() counts any number of `*` inside the parentheses as one, so the type code of the cast has
one pointer level. It leaves no dimensions either, so p_unary_operand() does not call ct_type_name() and the cast gets no row.

## 5. Not blocking

- Old, only with the peephole pass: `*(o ? (o ? (o ? q : q) : (o ? q : q)) : (o ? (o ? q : q) : (o ? q : q)))` of an `int32_t *q` prints garbage on both.
  With rows the head accepts it with a static local `row *q`, which the parent rejects. No entry found.
- Compile time: no growth beyond the parent's in 25 shapes of 100 to 800 items, nine of them also up to 4000. Sums of `(*p)[1][k]` and `s.r[1][k]` take about 20%
  longer than on the parent at 800 terms (0.54 s and 0.41 s, against 0.44 s and 0.35 s). Memory is equal where both compile.
- tdeclist.c and tgdeclst.c get other numbers for their static labels (`_Z0001`); the code is the same. With -g and -gline the record of
  `static row *(*h)(grid *)` in tfpdecl.c no longer has the dimension 3, which was wrong for a function pointer.
- 5000 nested `int16_t (*)(` in a parameter list crash both trees (stack).
- Rejected on both, so only gaps: some initializers with an enum or struct defined in a cast or a sizeof, a cast to a row pointer whose bound defines an
  enum, `(*(p + 1))->x` of rows of structs inside a printf argument.

## The findings of the second review

All five are fixed, in more shapes than their examples:
- 1 (inlined rows of pointers): 1600 programs of 6 element types, 13 forms and 9 arguments, inline and not: all right.
- 2 and 3 (`(&t)[0][i]`, changes through `*t`): 1728 programs of 12 row types, 3 scopes, 2 spellings and 24 forms: all right.
- 4 (rows of structs without a prototype): right in the shapes of trowdeep.c and with K&R parameters.
- 5 (third level): the forms of trowdeep.c are right. I did not search further, `char ***` is BUG-323.

## Tested

- fz.py with new seeds: 3800 programs on the head. All wrong values that I reduced are findings 1, 2, 4 and the old one in 5; I did not reduce every seed.
  4600 programs on the private copy without finding 1 (1100 with rows of `int16_t *`, 1000 without peephole): one wrong value, a case of finding 2.
- Arrays of row pointers: 4900 programs (7 element types, 3 scopes, 18 spellings of the array, 32 uses), 1200 of them without peephole. Only finding 2
  and the third level `&pp`.
- By hand, about 130 programs: initializers (members, tables, grids, negative steps, extern and incomplete arrays), function results, K&R lists,
  redeclarations, block typedefs, VLAs, unions, bit-fields, struct copies through rows, recursion, function pointers with row parameters, state
  after casts, sizeof and prototypes. Only the findings above.
- Slower code: no case found. Every program that costs more cycles on the head and that I reduced steps by the right size now, and did not on the parent.
  16 ordinary programs (matrices, walks, struct rows, argv, function tables, K&R) have the same cycles where the parent is right.
- 1219 .c files of tests/ (with known-bugs and diagnostics) and z88dk-benchmarks, plain, -g, -gline, -c and -fno-narrow -c: 994 compile on
  both. The code differs only in the new tests, tszrow.c, ttdstr.c, bug333.c and the two label changes of section 5.
- A copy of the head built with address and undefined-behaviour sanitizers: the 1219 files, 1549 generated, hand-written and damaged programs, and
  nesting to 5000 levels. No report except the stack overflow of section 5.
- mir_eliminate_dominated_indirect_loads(): read. Both conditions have no side effects that the other reads, so the order does not matter. The
  unchanged code of the test files agrees.

## Not checked

runall.py, prepush, the known-bugs and diagnostics runners, check-compile-scaling.py, dccpeep time, -bank-api output, uninitialised reads with a
memory sanitizer (the sanitizers used do not find them), and the correctness of the -g records.
