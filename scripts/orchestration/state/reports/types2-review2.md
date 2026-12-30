BLOCKING

Second review of types-globals: bc697bb3, caeff533 and c1b69119 against the parent b9514fcd and clang (-std=gnu99 -fsigned-char). Findings
1 and 2 are valid programs that are right on the parent and wrong or rejected on the head. Findings 3 to 5 are programs that the parent
rejects and the head compiles to a wrong value. All minimal programs give the same class of result with and without the peephole pass, and
all run clean in clang with -fsanitize=address,undefined. Each needs `<stdint.h>` and `<stdio.h>`. Steps, subscripts, comparisons and
initializers of row pointers, also behind two levels, are in very good shape otherwise: see "Tested".

## 1. BLOCKING, right on the parent: an inlined parameter that points to an array of struct pointers

    typedef struct { int16_t x, y; } St;
    St n[3] = { {1,2}, {3,4}, {5,6} };
    St *b[2] = { n + 2, n };
    static inline int get(St *(*p)[2]) { return (**p)->y; }
    int main(void) { printf("%d\n", get(&b)); return 0; }
    clang 6    parent 6    head 1914 (an address)

- The same for `(*p)[0]->y`, `p[0][0]->x`, `p[1][0]->x` (first element of a row), `return **p;` with `get(&b)->y`, and a row of one
  element.
- Also with a two-dimensional array `St *b[2][2]` as the argument, and with a parameter `St *p[][2]`.
- An element other than the first of its row was wrong on the parent too (it stepped by the struct); the head is still wrong there.
- Without `inline` the head is right. A row of `int16_t *` or `int32_t *` is right in most forms, but not in `((&p[1][0])[1] + 1)[0]`
  (wrong on both).
- Rows of `char *` are wrong on both: `static inline int get(char *(*p)[2]) { return (*p)[1][0]; }` gives 0 on the head. A typedef pointer
  (`typedef char *cp[2]; typedef cp *Cp; Cp q = b;` and `get(q)`) is rejected by the parent and compiles to 0 on the head.

Cause, as far as I followed it: the generated code reads `b+2` and prints it. The load of the element (`**p`) is missing and the member is
taken from the array itself. The tree that mir_lower_lvalue_address() sees is the same as without `inline`, except that the parameter is
the argument temporary `#itmp0`. So the level is lost after the tree, in what the MIR knows about the type of the temporary. I did not
find the line. compiler-bugs.md has no entry for it (BUG-299 and BUG-328 were removed as fixed).

## 2. BLOCKING, right on the parent: `(&t)[0][i]` of an array of row pointers as an argument

    int16_t a[4][3] = { {1,2,3}, {4,5,6}, {7,8,9}, {10,11,12} };
    int16_t (*t[2])[3];
    int get(int16_t (*p)[3]) { return (*p)[1]; }
    int main(void) { t[1] = a + 3; printf("%d\n", get((&t)[0][1])); return 0; }
    clang 11    parent 11    head DCC-E1002 unsupported expression statement near 'printf'

- Also `(*&t)[1]`, `*(*&t)`, `*(&t)[0]`, `(&t + 1)[-1][1]`, a run-time index, a member (`(&s.t)[0][1]`), rows of int32_t, and a `void *`
  parameter.
- `t[1]`, `*(t + 1)`, `(&t[0])[1]`, `(one ? t : t)[1]` are right on the head.
- Other uses of the same expression (`r = (&t)[0][1]`, `(*(&t)[0][1])[1]`) are rejected on both. Cause: not traced. The rows now come from
  the table type `pointer to array [2] of pointer to row`, which the parent did not see.

## 3. BLOCKING, rejected by the parent: a change through `*t` of an array of row pointers whose elements are not two bytes long

    typedef int32_t row[3]; row A[4];
    int main(void) { row *t[2]; t[0] = A; (*t)++; printf("%d\n", (int)((char *)t[0] - (char *)A)); return 0; }
    clang 12    parent DCC-E1002    head 4: it steps by an element

- 312 programs (13 row types x global, static, local x 8 forms). Wrong: `(*t)++` and `++*t` with rows of int8_t, int32_t, float, structs,
  and int8_t[2][5]. For structs also `*t += k` and `*t = *t + 1`. Right: every form with int16_t, `t[0]++`, `(*(t + 1))--`, `*(t + k) -=
  k`.
- Also for a member (`(*s.t)++`) and for a global `Rp t[2]`.
- `*t = A + 1` with rows of structs stores a wrong pointer: the same fault as BUG-316.
- The spelling `int32_t (*t[2])[3]` compiles on the parent and has the same fault there (4). It was covered by BUG-277, which this change
  removes from compiler-bugs.md as fixed. So it is no longer listed, and the typedef spellings now compile to the wrong value.

Cause: mir_lvalue_type() (dcc_mir.c:3434) takes a pointer level off the type of `t`. The type of an array names its elements already, so
the result is int32_t (or int8_t, St) instead of a pointer, and mir_lower_incdec() (dcc_mir.c:3744) then uses it. For two-byte elements
that path is skipped. In a private copy I returned the type without the decay when the symbol is an array (`base->is_array`):
the step of the program above becomes 12. I ran nothing else with that copy.

## 4. BLOCKING by the letter: a row of structs passed to a function without a prototype

    typedef struct { int16_t x, y; } St; typedef St row[2]; typedef row *Rp;
    row A[2] = { {{1,2},{3,4}}, {{5,6},{7,8}} };
    Rp q;
    int get(p) St *p; { return p->y; }
    int main(void) { q = A; printf("%d\n", get(q[1])); return 0; }
    clang 6    parent DCC-E1002    head 254

The row is probably passed as a struct value. With an ordinary spelling (`get(A[1])`, `get(*A)`, `St (*q)[2]`, a member, `int (*h)()`)
parent and head are equally wrong, so the fault is old. I found no entry for it in compiler-bugs.md. An entry with a reproducer would
settle it. Rows of int16_t are right.

## 5. Known limit behind newly accepted programs: a third pointer level (BUG-323)

The parent rejects these. By the letter they do not block, because the third level is listed as BUG-323, but the text there speaks of
rejected programs and of calls to a wrong address, not of wrong values. Please add these forms or reject them.

a. Rows of pointers behind two levels:

    int16_t e = 70, *b[2][2] = { {&e,&e}, {&e,&e} }; typedef int16_t *row[2]; typedef row *Rp; Rp q;
    int main(void) { Rp *p = &q; q = b; (*p)++; printf("%d\n", q == b + 1); return 0; }
    clang 1    parent DCC-E1002    head 0

   Also `get(*p)` with `row **p = t;` of an array `row *t[2]`: clang 72, head an address. With a global `row *q` both compile and are
   wrong.

b. The address of a `row **` with rows of int8_t or char:

    typedef int8_t row[3]; row A[2]; row **p;
    int main(void) { row *q = A + 1; p = &q; printf("%d\n", (int)(*(&p)[0] - A)); return 0; }
    clang 1    parent DCC-E1002    head -681

   Also `*(*(&p + 0))[0]` and `**&s.p`. Rows of int16_t and int32_t are right in all 56 programs of the matrix.

## 6. Not blocking

- Compile time: a sum of n terms `(*p)[1][k]` of a parameter `row **p` takes 0.04, 0.15, 0.55, 3.85 s for n = 100, 200, 400, 800 (parent
  0.02, 0.06, 0.11, 0.43 s). Also `s.r[1][k]` and `t[2][1][k]`. The parent has the same growth with a global `row *G` (`(*G)[k]`: 2.7 s
  for 800), and it compiled the new forms to wrong code. So more spellings reach an old slow path. No real expression is that long, but
  the path is worse than quadratic.
- `-gline`: a1.c, adaint.c, cint.c, cobint.c and fint.c in tests/ get extra `;@dcc-line` records, for the closing brace of an inlined
  function. The code is the same and the line is the right one. A 14-line program shows it: `static inline void w(int x) { push(x >> 8);
  push(x); }` with `push` inline too. Not traced; `end_line` now shares its storage with `ctype` in AstNode, so look there first.
- `offsetof(struct S, m[1])` counts elements for a two-dimensional member (2 instead of 6) on both.
- Rejected on both, so only gaps: initializers `cond ? a + 1 : a`, `&b[1] + 1` of a one-dimensional array, `(row[]){...}`, a block
  prototype that returns `Rp`, a cast of a row as an argument (BUG-307), `int16_t (*t[2][2])[3]`. `(int16_t[2][3]){...} + 1` as an
  initializer is wrong on both.

## The findings of the first review

I ran 25 programs with the forms of that review again, with and without peephole, and new spellings of them:
- 1 (elements behind two levels), 2 (file-scope arrays of `R`), 3 and 3b (`(*s.v)->x`, `(*v++)->x`), 5a (steps of a cast), 5b
  (initializers), 5c (function pointers that return rows) and 5d (`Rp *`): right, except for the parts named in findings 3 and 5 above.
- 4 (`char *` rows of a member): right for members and globals. In inlined functions rows of pointers are wrong: finding 1.
- 5e (inlined rows): right for rows of numbers and structs; wrong for rows of pointers: finding 1.

## Tested

- fz.py, a random generator of typed programs: a[4] of rows (1 or 2 dimensions, 8 element types), row pointers in 3 scopes, arrays of
  them, a struct with rows, row pointers and `row **`, steps and stores through any path, calls with ordinary, inline and K&R parameters,
  8, 16 and 32-bit indexes. About 13,000 programs. It found 1 to 5. With the forms of 3 and 5b left out: 3000 programs with peephole and
  1500 without, one wrong value, again a third level. Mode for programs that the parent accepts: 2500 programs, one regression (finding 2)
  and one more case of finding 3. Rows of `int16_t *`: 2000 programs.
- Argument steps (c1b69119): 128 programs, with and without peephole, none wrong on the head (26 are wrong on the parent). Steps through
  members, aliases (`int16_t **pip = &ip`), static locals, loops, switch, struct copies, memcpy, nested calls, several arguments and
  library calls. The check looks complete.
- Address constants: 151 programs (negative offsets, casts, members of members, enum and sizeof steps, designators, extern then
  definition, hidden names, static locals). No regression and no new wrong value.
- By hand: about 60 inline programs and a matrix of 118, 50 with structs by value, unions, bit-fields, compound literals, qualifiers,
  loops, big frames, recursion, function pointers, block typedefs, K&R lists. Only the findings above.
- 1015 .c files under tests/ (those that dcc compiles), plain, -g, -gline and -fno-narrow -c. The code is the same except for:
  the 16 programs of the bugs that the change repairs; ttdstr.c (string rows; its output is right on both); bug333.c, where one more line
  compiles (`(*(*&t))(5)` of an array of function pointers, right); bug366.c (other error output);
  the -gline records of section 6 (also ta1reset.c).
- Compile time of 18 shapes at 200 to 3200 items, and nesting to 10,000 levels in initializers and casts: no crash or hang, and the only
  growth beyond the parent's is the one in section 6.

## Not checked

The test suite, prepush, known-bugs and diagnostics runs, check-compile-scaling.py, sanitizers on dcc itself, dccpeep time,
z88dk-benchmarks, -bank-api output, the contents of -g records for rows, memory use of the compiler, and the causes in the source of
findings 1, 2 and 4.
