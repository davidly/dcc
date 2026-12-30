NON-BLOCKING ONLY

# Closing look: bb0abaf6 (against 2bb515a0)

Finding 6 is gone: its program, the second form and the 72 programs of the table of assignments and steps in conditions equal clang. In the
matrix that found it (1971 uses of a byte pointer behind `T ***`) every program is now right on the head, 173 to 188 of each half on the parent.
No blocking finding in the three hunks. Three old faults, each the same on parent and head:

## A. `*va` of a variable-length array of pointers reads the wrong place

    #include <stdio.h>
    char s[4];
    void f(int n) { char *va[n]; va[0] = s + 2; printf("%d\n", (int)(*va - s)); }
    int main(void) { f(2); return 0; }

    clang 2    parent -2125    head -2125    (without dccpeep -2180 on both)

- `*va += 1;` alone is wrong on both. `r = k ? (*va += 1) : 0;` and similar are rejected on the parent and wrong on the head: newly accepted, old
  fault (allowed by types2b-brief4.md). `va[0]` and `*va = v` are right.
- Cause not looked for.

## B. dccpeep deletes initialising stores of an array when a struct or union local is never used

    #include <stdio.h>
    union U { long l; };
    void f(void) { union U r; char g = 17; union U z[3] = {0}, *p = z; printf("%ld\n", p[2].l); }
    int k(void) { return 5; }
    int main(void) { char t[60]; int i; for (i = 0; i < 60; i++) t[i] = 9; printf("%d ", t[k()]); f(); return 0; }

    clang 9 0    parent and head 9 2029975552    without dccpeep 9 0 on both

- Cause, from reading the assembly, not proved by a patch: dcc writes `;@dcc.frame-objects -4:4 -13:12 -15:2` and
  `;@dcc.frame-private -4:4 -15:2`. The slot of the unused `r` (-4 to -1) overlaps the array (-13 to -2) and is called private, so dccpeep takes
  the stores to -4, -3 and -2 for dead ones.

## C. A member of the struct returned by a call through a parenthesised function name

    #include <stdio.h>
    struct B { int a; int b; };
    struct B mk(void) { struct B r = {5, 6}; return r; }
    int main(void) { printf("%d\n", (mk)().b); return 0; }

    clang 6    parent and head: "internal: function has more locals than its frame scan counted"

- It needs a function name in the parentheses AND a member of the result. `(fa)(5).b` of a pointer fa, `r = (mk)()` and `mk().b` are right.
  My earlier wording, `(fa)(x)` with a struct result, was too wide.

## Checked

- `*array = v` and steps: 13906 programs (19 element types: chars, words, longs, float, _Bool, enum, struct, union, pointers, row and function
  pointers, `void *`, volatile; 29 spellings: locals, statics, globals, members beside bit-fields, 2 and 3 dimensions, VLAs, typedefs, through pointers,
  inlined setters; seven of eight shards; one without dccpeep, one with -fno-narrow). No regression. The hunk repairs 40 to 70 programs in each shard.
  All programs wrong on the head are A or B.
- Pointer assignments and steps as values: 3800 more programs of the matrix of the first look: no regression.
- Speed: of the programs right on both trees with different code in one shard (34), none is slower on the head.
- Ordinary function-pointer programs: 222 without dccpeep and with -fno-narrow, code identical. Corpus, 3 modes: nothing newly rejected.
- Compile time, chains, nested arms and long functions: nothing exponential. `if ((*q = g) == 0)` repeated 80, 160 and 320 times takes 34, 188 and
  1195 ms; the parent rejects it, and takes 34, 191 and 1206 ms for the same function with `int`. An old property.
- Address and undefined-behaviour sanitizers: 2423 inputs, no report. (No build for uninitialised reads this time.)

## Not checked

runall.py, prepush, check-compile-scaling.py, the known-bugs and diagnostics runners, contents of -g records, other hosts, one of the eight shards.

# Third look: b6615755 (against 2bb515a0)

Findings 1 to 5 are gone. The new code of b6615755 itself shows no blocking fault. One regression, finding 6, blocks by rule 1; it is
older than b6615755 (present in 7c1bbfba, ac186234, 3a445344 and 05f2e735), and I missed it in the first two looks.

## 6. Blocks: a stepped byte pointer reached through `T ***` is rejected as an arm of `?:` or in a comparison with 0

    #include <stdio.h>
    char a[4]; char *p[2] = { a + 1, a + 1 }, **w[1] = { p };
    void f(char ***v, int k) { k ? (**v += 1) : (**v -= 1); }
    int main(void) { f(w, 1); printf("%d\n", (int)(p[0] - a)); return 0; }

    clang 2    parent 2    head DCC-E1002: unsupported expression statement near 'k'    (with and without dccpeep)

Second form: `n = (**v += 1) != 0;` clang 2 11, parent 2 11, head DCC-E1002.

- Lvalues: `**v`, `*v[1]`, `v[1][0]`, `**&v[k]` of `char ***v`, also `const char` and `uint8_t`. Uses: `k ? (X += 1) : (X -= 1);`, the same with
  `X = X + 1`, with `0` or an int as the other arm, under `(void)`, in the step of a `for`, in `if (...)`; and `(X += 1) != 0`.
- For `int ***` the parent compiles these forms but steps by one byte, so there the rejection replaces a wrong value.
- `X++`, `if`/`else`, `&&`, `if (X += 1)`, `!(X = q)` and arms cast to void are right on the head.
- The same forms on `*x` of `char **x` are rejected on BOTH trees, and so is `if ((*x = q) == 0)`.
- Cause, proved: the case AST_ASSIGN of `ast_pointer_expr_type` (dcc_ast_classify.c) accepts only a plain name on the left. The parent took
  `**v` for a plain int, so the int path accepted it; the head knows it is a pointer and the pointer path declines. In a private
  tree I let that case also accept a left side for which `ast_pointer_expr_type` succeeds without no_deref (and `ast_expr_supported(n)`): this program,
  the second form, and all 72 programs of a table of assignments compared with 0, NULL or a pointer (`T **` and `T ***`; char, int, struct) then equal clang.
  That trial is a proof of the cause, not a reviewed fix: I did not run the test suite, the matrices or the size comparison on it.

## Not blocking: wrong on both trees

- `(*(&f + k))(9)`, `(*(k, &f))(9)`, `(*(k ? 0 : &f))(9)` with a function pointer f: wild jump on both. `(&f + k)[0](9)` is right on both.
- Calls through `F (*pa)[3]` with long or float (BUG-330).
- `*(&ps->h + 1)` and a call through the result of an inlined `va_arg(a, F)`, with a struct result.
- The step and `sizeof *` of `(z ? (void *)0 : x)` for `T **x`, and of `(k ? x : (void *)(T)0)`.
- `(fa)(x)` with a struct result ends both compilers with "function has more locals than its frame scan counted".
- Three programs run slower on the head (`(p = ga)[1]`, `(k, ga)[1]`, `(getp(0) + 1)[0]` with an int argument for a float parameter): the parent passes the wrong type there.

## Checked

- 203 spellings of a callee, up to 17 signatures (3349 programs), and 700 random ones in loops, conditions and inlined bodies: no regression.
- `?:` with `void *` arms, casts and 0: 4068 programs. 6 apparent regressions are comparisons with a `sizeof *x` that is wrong on both; the steps are equal.
- Ordinary function-pointer programs: 222, 217 right on both, code byte-identical. Ordinary pointers: 2520, code identical; 979, 1278 and 1900 more, no regression but finding 6.
  Pointers to pointers to function pointers: 7203, none wrong on the head.
- 1971 programs of uses of a byte pointer behind `T ***`: 18 right on the parent and rejected on the head, all finding 6.
- 978 corpus files in 3 modes: nothing newly rejected. Compile time of 11 nested shapes: no growth beyond the parent's.
- Memory and address sanitizer builds of b6615755: 1808 inputs, no report.

## Not checked

runall.py, prepush, check-compile-scaling.py, the known-bugs and diagnostics runners, the contents of -g records, other hosts, fastcall and
variadic functions through pointers. One random run (p2, 800 programs) ran out of its time limit and gave no result.

# Second look (f72b07ce against 2bb515a0)

BLOCKING: the three findings of the first look are gone, nothing that is right on main got worse, but two forms of calls that main rejects are accepted and wrong (rule 2).
Programs: `/dev/shm/types2b-review4/x/` (k2, k4, k6, k8; matrix `p8.py`, table `t6.py`).

## 4. BLOCKING (rule 2), new in f72b07ce: `(*w)[1](x)` of an `F **w` is called without its prototype

    typedef int32_t (*F)(int32_t); int32_t up(int32_t x) { return x + 1; } int32_t tri(int32_t x) { return x * 3; }
    F ga[2] = { up, tri }, *gw[1] = { ga };
    int main(void) { F **w = gw; printf("%ld ", (long)(*w)[1](70000L)); return 0; }

    clang 210000    parent DCC-E1002    3a445344 DCC-E1002    head 13392

- Wrong when a parameter or the result is not an int: long, float, or an int argument for a long parameter. `void (*F)(int32_t)`, `(*w)[1](5)`: the function gets 5
  and a random high word (k8.c). `(*(*w + 1))(5)` of the same F too; with a long or float result that second form is wrong on main as well.
- Also `(**z)[1]`, `(*z)[0][1]`, `(*s->w)[1]`. Right: `w[0][1](x)`, `(**w)(x)`, `(*w[1])(x)`, `(***z)(x)`, with all 17 signatures (struct arguments and results included).
- Cause, from reading, not proved: ast_callable_expr_prototype() strips first every `*` and then every `[]` of the callee. `(*w)[1]` has the `*` below the `[]`, so it finds
  no symbol and returns no prototype; the call is then made with default types. `*(*w + 1)` ends at a sum, with the same result.

## 5. BLOCKING (rule 2), older than f72b07ce, missed in the first look: `(*tab)(5)` of an array of `void` function pointers

    void one(int x) { printf("one%d ", x); }
    void (*tab[2])(int) = { one, one };
    int main(void) { (*tab)(5); printf("end\n"); return 0; }

    clang "one5 end"    parent DCC-E1002    3a445344 and head: compile, print nothing (the call jumps to the array)

- With and without a typedef, and for `FT *tab[2]` of a function type FT. `(*tab)(5)` with `int` functions is BUG-317 and wrong on main in the same way.
  So the cause has a number, but main refuses the `void` form. If you count that as "BUG-317 as on main", this one is only a note.

## Newly accepted, old fault

- `(f = **w)(70000L)`: no prototype. main has the same fault in `(f = g)(70000L)` and `(k, f)(70000L)`.

## Findings 1 to 3 of the first look: gone

- 1: g9.c equals clang; `void **` matrix (2645) has no regression left. The newly accepted used results of `*x += n` of other pointers: none wrong in 2600 + 700 programs.
- 2: g12 to g16 right; the matrix of 7203 programs over pointers to function pointers has no wrong one left (first look: 1038 wrong on both, 180 newly wrong).
- 3: 140 levels 0.09 s; 125 levels at 16 source layouts at most 0.06 s. No other shape got slower.
- Cache: I built the head with and without slot 3 and compared 9679 programs (commas and `?:` with `+=` in all positions, conditions, calls, tests/): same answers, same code.

## Tested

- Calls: 133 spellings of a callee (plain, `*`, `**`, `&`, arrays, members, nested members, unions, parameters, results of calls, casts, `?:`, comma, assignment, static,
  volatile, const) with 17 signatures (2261), and 3600 random ones in loops, conditions, tables with a null end, inlined, half of them without peephole: no regression.
  One program that was right on the parent (`(**&p)(r, 1)` with a struct) is right there by luck; k1.c is wrong on both.
- Commas and conditions with changes inside (1700), ordinary pointers (2520, code identical), `T ***` and rows (700 + 2600): no regression.
- Corpus, 978 files, three modes: nothing newly rejected; the code differs from main in the same seven files as before.
- Cost: of 1900 programs with calls that are right on both, only `(*w[1])(...)` with a float is slower. main is wrong there (k5.c); it is right by luck in the matrix.

## Not checked

runall.py, prepush, check-compile-scaling.py, the known-bugs and diagnostics runners, -g records, other hosts, sanitizers on f72b07ce, functions with a register calling
convention called through pointers, variadic function pointers, and the causes of 4 and 5 by a trial change.

# First look (3a445344), verdict BLOCKING

Review of types2b, final version: 3a445344 (`tyf`) against 2bb515a0 (`tyo`) and clang (-std=gnu99 -fsigned-char). Private copies of both builds.
Findings 1 and 2 block. Finding 3 blocks only by the letter of rule 3. S1, S2, S3 and findings 1 to 9 of the earlier report are gone.
Results are the same with and without dccpeep. Programs: `/dev/shm/types2b-review4/x/` (g9, g12, g13, g15), harness `h.py`.

## 1. BLOCKING (rule 1): the used result of `*x += n` of a `void **x` is rejected

    void *f(void **x, int n) { return *x += n; }
    int g(void **x, int n) { if (*x += n) return 1; return 0; }
    int h(void **x) { while (*x -= 1) return 1; return 0; }

    clang  101 101 401 401 1 501 1 ff 1 200 ...      parent  the same      head  DCC-E1002 (return, if, while)

- Six start values with carries and borrows (0xff, 0x1ff, 0x7fff among them), 54 printed values: all right on the parent (g9.c).
- Also in `for (;*x += 1;)`, and for `*x++`, `*(x + 1)`, `*s.p`, `*s->b`, `*f()`, `*(void **)y`, `**&x` as x. `void *` arithmetic is a GNU extension,
  but both compilers take it; a bump allocator (`return *heap += n;`) has this form. `*x += n;` as a statement and `x->p += n` are accepted.
- Cause, proved: `*x` of a `void **` had the type char on the parent and has `void *` now. ast_assign_supported() (dcc_ast_support.c, lvalue `*`) then takes its
  pointer branch, which wants `expr_result_dead`. Without that condition g9.c compiles and all values equal clang (private build). I tested only g9.c with it.
- `char **`, `int16_t **` and others are rejected on both. `**v += k` of `T ***` (char, int16_t, int32_t) is accepted on the parent and rejected on the head, but the
  parent is wrong there (one byte, or a step of 1), so that is no regression. The same holds for `*u += n` of a `void ***` and `**u -= 1` of a `T ****`.

## 2. BLOCKING (rule 2): pointers to pointers to `void` function pointers are accepted and wrong

    typedef void (*F)(int);
    void one(int x) {} void two(int x) {}
    F tab[4] = { one, two, one, two }, *row[2] = { tab, tab + 1 }, **top[1] = { row };
    int f(F **w) { F *p = *w + 1; return (int)(p - tab); }
    int main(void) { printf("%d\n", f(row)); return 0; }

    clang 1    parent DCC-E1002 (unsupported initializer expression)    head 0 (a step of one byte)

- `F *p = **v;` of `F ***v` (g13.c), and `g(**v)` (g15.c): clang 0, parent DCC-E1002, head -896: garbage. A call through that p would jump to a random address.
- Also `r = *w + k`, `*w = *w + 1`, `*v + 1` of `F ***v`, `(**v) + 1`, `if (w[1]++)`: 180 of 7203 programs of a matrix are rejected on the parent and wrong on the head.
  Some of the 180 (`if (w[1]++)` and the like) are excused, because the step alone is wrong on the parent.
- `*w + 1` and `**v` read as a value were rejected on the parent in every context I tried, so I do not count these two as "old fault".
  With `int (*F)(int)` `*w + 1` and `**v` are right on both; `(**v) + 1` is wrong on both. With results `char *` or a struct pointer they are wrong on both.
- Cause, from reading, not proved: the type code of F is that of `void *`, so `*w` looks like `void *` (step 1). The parent turned every
  `void` base into char and so refused; the head does that only at depth 0, and the type table does not keep a type for a pointer to a function pointer.

## 3. By the letter (rule 3), of little practical weight: a deeply nested `?:` in the condition of a `?:`

    if ((((a ? p : q) ? p : q) ? p : q) ...) k = 1;     /* 120 levels or more */

- Head: 100 levels 0.04 s, 120 levels 2.4 s, 140 levels not finished in 6 s. It depends on the addresses of the nodes: with the length of the path of the source
  the same file takes 0.06 s or does not finish. The parent rejects the program; the same nesting with int arms takes 0.06 s on both.
- With arms of 20 to 60 terms, 50 levels are enough; 30 levels take 0.3 s at most.
- Cause: suspected, from reading and from the sizes. ast_expr_supported() has a cache of 4096 entries indexed by the address / 16. An expression tree over 64 KB
  overwrites its own entries, and ast_value_is_pointer_word(), which is not cached, now walks down through ast_pointer_expr_type() as well.
- No program with a normal expression comes near this.

## Newly accepted, old fault

- `(**v)++` as a statement of `F ***v` with `void` functions: no step. The used value of the same expression is accepted and wrong on the parent.

## Wrong on both (not blocking)

- `char **w; (*(k ? w : 0))++;` changes nothing; also `void **`, `+=`, `--`. (`*(k ? w : w + 1)` of a `void **` too.)
- `*s->b = q;`, `++*s->b;` of `struct S { struct Q *b[2]; }` writes over the neighbours (BUG-316).
- `sizeof *X` of elements behind pointers to function pointers.
- Compile time of `(@)->n` nested 25 times is over 6 s on both.

## Tested

- Earlier findings: the minimal programs with peephole, without, and with -fno-narrow; five values of MALLOC_PERTURB_ give one file for finding 1; the scripts h1 to h23
  and e1 to e7, run and run2 of the last look (about 25000 programs): no regression in the parts I read (the summary and lines marked as regressions).
- Pointer conditions: 46 expressions, 35 contexts, 26 kinds of storage (globals, locals, frames over 127 bytes, volatile, members, unions, arrays, `T ***`), inlined and
  plain helpers, `va_arg`: about 13000 random programs, part of them without peephole, with -fno-narrow, with stack check. No difference.
- 145 special expressions (rows, function pointers, strings, calls, casts, `?:`, commas) in 27 contexts (3843): no regression.
- Ordinary uses of pointers with one and two levels (7560 programs): the code of the head is that of the parent, byte for byte.
- `T ***`, rows, steps, stores and `+=`: about 9000 random programs with 1 to 3 statements; 45 lvalues, 50 uses, 10 types (7800); `void **` (2645): findings 1 and 2.
- `p += n` and `p -= n` with a used result: 5200 programs, 10 target types (1 to 300 bytes, rows, `void`), 12 kinds of storage, 24 kinds of n (byte, long, calls,
  side effects), 24 contexts, one half with -fno-narrow: no regression; the differences left are the 8-byte pointers of the host.
- Corpus: 978 files of tests/, plain, `-c -fno-narrow`, -g. Code differs only in tarrcast, tcondarg, tdeclist, tgdeclst, tszrow, ttdstr, and tfpdecl with -g.
- Matcher `pointer-condition-main`: 500 mutants of tptrcnd.c (numbers, operators, names): output (first 3000 bytes) and cycles equal the parent's.
- Cycles: programs right on both whose code differs (about 1100). The slower ones that I looked at do two bytes where the parent does one, or a row step that was wrong.
- MemorySanitizer, address and undefined sanitizers: 1963 inputs (random, damaged, part of tests/): no report.
- Compile time: 36 shapes of nesting, 9 of long functions: finding 3 only.

## Not checked

runall.py, prepush, check-compile-scaling.py, the known-bugs and diagnostics runners, dccpeep time, -g records and -gline, programs on the other hosts; scripts c3, rp4 and
h22 of the last look (they stop for a missing argument), and h16; every slower program one by one; the fix of finding 1 beyond g9.c.
