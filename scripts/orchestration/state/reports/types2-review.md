BLOCKING

Review of bc697bb3 (types-globals) against its parent b9514fcd and clang (-std=gnu99 -fsigned-char).
Findings 1 and 2 are valid programs that are right on the parent and wrong or rejected on the head. Findings 3, 3b, 4 and 5 are programs
that the parent rejects and the head compiles to a wrong value. The minimal programs of findings 1 to 4 give the same results with
and without the peephole pass, unless a line says otherwise. Each program needs `<stdint.h>` and `<stdio.h>`.
Single pointers to rows (members, static locals, parameters, globals, locals) are otherwise in very good shape: see "Tested".

## 1. BLOCKING, right on the parent: the element behind two pointer levels

`row **p` as a parameter or global, `Rp *p` in every scope except static locals, and arrays of `Rp`, have lost the row. The parent
kept a (wrongly placed) row that made these right. All fail for `**p`, `*p[0]` and index 0, not only for the `(*pp)[1][2]` form
that the change lists as not fixed. s6rowstep-review1.md, findings 1 and 2, blocked an earlier branch for the same forms.

    typedef int16_t row[3]; row *q0; int16_t buf[9] = {1,2,3,4,5};
    int f(row **p) { int16_t *z = **p; return z[1]; }
    int main(void) { q0 = (row *)buf; printf("%d\n", f(&q0)); return 0; }
    clang 2    parent 2    head 0, no error

    void f(row **p) { int16_t *z = **p; z[1] = 77; }     /* then buf[1]: clang 77, parent 77, head 2: a store to a wild address */

    int f(row **p) { return (**p)[1]; }                  /* clang 2, parent 2, head DCC-E1002 unsupported return expression */

- Rejected on the head too: `***p`, `(*p)[0][1]`, `p[0][0][1]`, `*(**p + 1)`, and `(**p)[1]` of a parameter `row *p[]`.
- An assignment instead of an initializer (`z = **p;` with a global `row **p`): clang 2, parent 2, head DCC-E0920.
- Local: `Rp *p; row *q; q = a; p = &q;` then `(**p)[1]`, `***p`: right on the parent, DCC-E1002 on the head.

Arrays of a pointer typedef:

    typedef int16_t row[3]; typedef row *Rp; int16_t a[4][3] = {{1,2,3},{4,5,6}}; Rp t[2];
    int main(void) { t[0] = a; t[1] = a + 1; printf("%d\n", (**t)[1]); return 0; }
    clang 2    parent 2    head DCC-E1002

    int main(void) { Rp t[2]; int16_t *z; t[0] = a; t[1] = a + 1; z = *t[1]; printf("%d\n", z[1]); return 0; }
    clang 5    parent 5    head DCC-E0920 (as an initializer, `int16_t *z = *t[1];`, head compiles it and prints -260)

The same with a member `struct S { Rp t[2]; } s; z = *s.t[1];` (clang 5, parent 5, head DCC-E0920; as an initializer head prints -260).

Cause: `typedef_row()` (dcc_types.c:138) accepts exactly one pointer above the row. adjust_typedef_parameter() (dcc_func.c:1792) and
parse_function_or_global() (dcc_func.c:3826) then record nothing for two levels, so `**p` has type int16_t and is loaded as a value.
The parent recorded the row for any depth. A repair needs the row at its own depth (BUG-277, BUG-367), or an error for the
forms that initialize or pass a pointer from `**p`; the forms that the parent compiled right must stay.

## 2. BLOCKING, right on the parent: a file-scope array of a typedef `T (*R)[N]`

    typedef int16_t (*R)[3]; int16_t a[4][3] = {{1,2,3},{4,5,6}}; R t[2];
    int main(void) { t[0] = a; t[1] = a + 1; printf("%d\n", *t == a); return 0; }
    clang 1    parent 1    head 0

Also `*(t + 1)`, `*(t + k)`, `r = *t; r[1][1]` (clang 5, parent 5, head 0), `g(*t)`, `t[1] > *t`; with `extern R t[2]` and a later definition.
`t[0]`, `t[1]` and the same array in a function are right. No error is given.

Cause: dcc_func.c:4243 and 4299 give the array `pointee_dims` from `row_typedef`, so `*t` is taken for a row object and yields its address
instead of loading the pointer. `row *t[2]` and `Rp t[2]` at file scope have this fault on the parent as well (parent 0, head 0). The typedef
`R` was right only because the parent did not see its row; now it joins them. Repair the load of `*t` when `pointee_dim_count` is set, or do
not set it for `R`.

A second way in, from the declarator list: `row *w(int16_t (*q)[5]), *t[2];` then `*(t + 1) == a + 1`: clang 1, parent 1, head 0. The parent
was right because the parameter list had replaced the row; alone, `row *t[2];` is wrong on both.

## 3. BLOCKING, rejected by the parent: `->` through `*` of a member that points to an array of structs

    typedef struct St { int16_t x, y; } St; St b[2][2] = {{{1,2},{3,4}},{{5,6}}}; struct S { St (*v)[2]; } s;
    int main(void) { s.v = b; printf("%d\n", (*s.v)->y); return 0; }
    clang 2    parent DCC-E1002 near 'printf'    head 0

    int main(void) { s.v = b; (*s.v)->y = 9; printf("%d\n", b[0][0].y); return 0; }
    clang 9    parent DCC-E1002    head 2: the store goes to a wild address

- The rejected construct is this expression itself, so this is not a fault let in by something else in the file.
- Every member path has it: `s.`, `ps->`, `as[k].`, nested, union, local and static local struct, function result. Also `(*s.v++)->x`, and after `s.v++`.
- Also `typedef sar *Sar; Sar v;` at file scope with `(*v)->y` (clang 2, head 0). Static locals: finding 3b.
- Right: `(**s.v).y`, `s.v[k][1].y`, `(*s.v + 1)->y`, `(*(s.v + 1) + 1)->y = 9`, `(*v)->y` of a local, parameter or static local.
- A plain file-scope `St (*v)[2]` with `(*v)->y` is wrong on both (0).

Cause, by the values and not traced: `*s.v` is loaded as a pointer (the first word of the row is taken for an address) instead of being the row
itself. The change makes a member with a row reach this path (dcc_ast.c:249, dcc_mir.c:3317).

## 3b. BLOCKING, rejected by the parent: `(*v++)->x` of a static local in an argument uses the new value of v

    typedef struct St { int16_t x, y; } St; St b[2][2];
    int main(void) { static St (*v)[2]; b[0][0].x = 7; b[1][0].x = 10; v = b; printf("%d\n", (*v++)->x); return 0; }
    clang 7    parent DCC-E1002 near 'printf'    head 10

The same for `->y`. Right: `t = (*v++)->x;`, a call of a user function, `(**v++).x`, a store through it, `St (*v)[2]` as an ordinary local, and the same program
without the two stores to b. In the output the old value of v is saved to the frame, v is stepped, and then the load reads v from memory
again instead of the saved value. So the fault is in the lowering or in the selection of the load, not in the declaration; I did not look for the place.

## 4. BLOCKING, rejected by the parent: a member of a typedef that points to an array of pointers

    char *b[2][2] = {"ab","cd","ef","gh"}; typedef char *row[2]; typedef row *Rp; struct S { Rp r; } s;
    int main(void) { s.r = b; puts(s.r[1][1]); return 0; }
    clang gh    parent DCC-E1002 near 's'    head prints an empty line

- Also `strlen(s.r[1][1])` (3 expected, head 0), `strcmp(s.r[1][1], "d3")`, `char *p = s.r[k][k]`, and for `int16_t *`: `s.r[1][1]++`, `s.r[1][1] += k`.
- A global `Rp r` is right.
- Spelled without the pointer typedef (`char *(*r)[2]` in the struct), the parent compiles it and is wrong too: parent and head both print nothing.
  The commit says that members keep their row, so the head should get this right or reject it.

## 5. By the letter also blocking: a known fault behind a newly accepted object

The parent rejects these only because it takes the object for an array. The faulty expression is equally wrong on the parent with `row *p` or
with a written-out type. You decide whether they block; an error message or a fix of the old bug would settle them.

a. A step of a cast (BUG-371). The entry says "in an argument"; it is every use.

    typedef int16_t row[3]; typedef row *Rp; int16_t b[6] = {1,2,3,4,5,6}; Rp p;
    int main(void) { p = (row *)b + 1; printf("%d\n", (*p)[0]); return 0; }
    clang 4    parent DCC-E1002 near 'p'    head 2

   In 10 kinds of object x 11 spellings (`(row *)b + k`, `(Rp)b + 2`, `&((row *)b)[2]`, `(row *)((grid *)b + 1)`, ...) 100 of 110 are wrong on the head; 60 of
   them are wrong on the parent and 40 are rejected there. With `row *p` parent and head both give the element step.

b. An initializer of a global or static `Rp` (BUG-280): `Rp p = (Rp)a + 1;`, also `&s.m[1]` and `(void *)(a + 1)`. `p == a + 1`: clang 1, parent DCC-E0906, head 0.
   A struct initializer `struct S { Rp r; int16_t n; } s = { a + 1, 3 };` is off by elements on both; BUG-280 does not mention that form.

c. A function pointer typedef whose result is a row pointer (stated as not fixed):

    typedef int16_t row[3]; typedef row *(*Rfp)(void); int16_t buf[9];
    row *idf(void) { return (row *)buf; }
    Rfp f;
    int main(void) { f = idf; printf("%d\n", (int)((char *)(f() + 1) - (char *)buf)); return 0; }
    clang 6    parent DCC-E1002 near 'f'    head 2

   Also `f()[k]`, and `Rfp` as a local, static or member. `row *(*f)(void)` and a parameter `Rfp f` give 2 on the parent.

d. A typedef of `Rp *` (BUG-277): `typedef Rp *Rpp; Rpp p;` in every scope but a parameter: `(*p)++` (clang 1 for `q == a + 1`, head 0), `*p + 1`, `p[1] + 1`,
   `int16_t *z = **p`, `sizeof **p`. A parameter `Rpp p` is wrong on the parent.

e. An inlined function (near BUG-299, which names a local array only; this is a global one):

    typedef int16_t grid[2][3]; int16_t a[2][3] = {1,2,3,4,5,6};
    static inline int f(grid z) { return z[1][1]; }
    int main(void) { printf("%d\n", f(a)); return 0; }
    clang 5    parent DCC-E1002 near 'return'    head -15616

   The same with `typedef int16_t (*R)[3]; f(R z)` and with `grid *z` and `grid z[2]`; stores (`z[1][1] = 5`) hit a wild address. `int16_t (*z)[3]`, `int16_t z[2][3]`,
   `row *z` and `row z[2]` are wrong on the parent as well. Without `inline` the head is right.

## 6. Not blocking

- `p = *s.v;` for a member `St (*v)[2]` and `z = s.r[1][1];` for a member `int16_t *(*r)[3]` are rejected on both.
- Some forms that were wrong on the parent are rejected now, for instance `(*p)[1][2]` of a parameter `row **p` and `sar z[2]` with `z[1]->y`. That is better than before.
- `-bank-api` output changes for a struct with an `Rp` member: size 9 becomes 5. The new number is right.

## Tested

Values, clang against parent and head (stack check on; with peephole unless noted). "Wrong" excludes faults of my generator.
- Single pointers to rows: 9 element types and shapes x 3 spellings x 24 access paths x about 140 uses (steps of 8, 16 and 32 bits, negative counts, ++ and --,
  differences, comparisons, comma, conditional, loops, structs copied, returned and in compound literals, qualifiers, element stores).
  Random samples of 4000 (peep) and 6000 (no peep): no wrong value on the head other than BUG-371.
- Rows of structs, strings, pointers, function pointers, uint8_t, int32_t, float and 2-D rows: 6957 programs. Findings 3, 3b and 4 only.
- Parameters: 63 forms x 5 kinds of function (prototype, K&R, function pointer, inline): 8820 programs. No regression; finding 5e.
- Pointers and arrays of row pointers, grids, function pointers, plain rows in 11 scopes: 8148 programs. Findings 1, 2, 5c and 5d.
- Typedefs of typedefs, arrays of them, lists after a function with row parameters, anonymous structs, unions, extern then definition: 5579 programs.
- Initializers: 1056 programs. Finding 5b.
- By hand: about 100, with block typedefs that hide others, block prototypes, bit-fields beside row pointers.
- m.py, rev.py and 300 lists of lists.py: no regression beyond the findings; all 300 lists give the code of single declarations.

Generated code, head against parent:
- All 1233 .c files under tests/ and z88dk-benchmarks, plain and with -g, -gline, -fno-narrow, -c and -fstack-check: identical (8 compile on neither), except the seven known-bug
  programs that the change repairs (and tstdc.c, which contains the time).
- 8304 programs with rows: 5388 compile on both, 3314 differ. In the longer ones that I looked at, the parent had left out a load or used a wrong step and was right by luck.
  I did not look at all of them.

Compile time: 7 shapes at 200 to 1600 items (declarations, lists, typedefs, members, steps, parameters, statics), dcc only. Declarations grow linearly; steps of a
member take the same time as steps of a global row pointer. Several shapes reach a table limit on both.

-g: read for one program; globals and parameters of type Rp carry their row, members do not (as before).

## Not checked

The test suite, prepush, known-bugs and diagnostics runs; check-compile-scaling.py; dccpeep time; sanitizers on dcc; linking and running banked or ROM programs (only
-bank-api output of three files); debug output beyond one program; member lists of several declarators after function pointers beyond lists.py and the old
review cases; the cause of findings 3, 3b and 4 in the code.

Generators, not kept for long: /tmp/claude-1001/s/644827568338/scratchpad/review-ty2 (A.py to F.py, size.py, scale.py, t1.txt to t14.txt with try.py).
