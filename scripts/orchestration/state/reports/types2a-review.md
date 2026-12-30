CLEAN for a74985b4 (finding 1 of the first version is corrected; nothing new found)

Second review, a74985b4 against the parent build e643c785. Judge: clang -std=gnu99 -fsigned-char.

1. Finding 1: both programs are rejected again, also with an assignment in place of the initializer. The 32 random
   single declarations of the first review are all rejected on both trees. `Rpp a, *v` and `F a, *v` still compile to
   the parent's wrong value.
2. Single declarations against the parent, assembly and messages: 250 new seeds over one typedef, 6 differ; 330 seeds
   over a second typedef (the first seeds of the old run), 5 differ. Of these 11,
   seven are function pointers whose parameters have array or row types, three are `row (*p)[2]` forms, and one is
   `Fn *v0(Rp q, Rp *r);`, which both trees reject with 7 errors and different messages.
   The earlier `Frr *v` seeds are identical to the parent again.
3. Lists: none got worse. The 330 seeds over a second typedef hold 78 lists: 56 equal the separate declarations,
   19 equal the parent, 3 differ from both. Two of these are `T * volatile a, b;` over a row pointer, where b
   no longer takes the `volatile` of a; the third is a list over a function typedef that the parent rejects.
   42 programs were run with the first declarator `*a`, `**a`, `*a[2]` or `*a, c` over `char **x[3]` and
   `char *(*x[2])(int16_t)`, and `*a`, `* volatile a` over `row **`, `row *(*)(row *)` and `row *`: 30 right on both,
   10 rejected on both, 2 not accepted by clang. The random lists over one typedef were not run again.
   Forms such as `char **x[3]; x *v = ...;`, right in the first version, are rejected again as on the parent.
4. Finding 2 has no form beyond BUG-323 in what I tried: 20 result types (integers, float, struct, pointers, function
   pointers, row pointers, pointers to them), 3 parameter lists with array types, each use against the same
   declaration with `int16_t q`; 312 programs. 12 are rejected by the parent and wrong on the head, all with the
   result `Fp *`, called as `(*v(x))(3)` or `(**v(x))(3)`; with `int16_t q` both trees are wrong too. 162 programs
   that the parent rejected are now right. None that was right on the parent changed.

About 1000 programs, 4 at a time. Compile time and invalid input were not measured again: the change adds one
comparison per declaration.

# First version (754aa860)

Verdict then: BLOCKING (finding 1).

Review of 754aa860 (types-decl) against e643c785. Judge: clang -std=gnu99 -fsigned-char.

## 1. BLOCKING: `T *v` of a typedef with two pointer levels that reaches a row was rejected and is now silently wrong

A single declaration, no list needed:

    #include <stdint.h>
    #include <stdio.h>
    typedef int16_t row[3];
    row *nx(row *r) { return r + 1; }
    typedef row *(*F)(row *);
    int16_t buf[12] = { 0, 1, 2, 3, 4, 5 };
    void *tab[2] = { (void *)nx, (void *)nx };
    F *v = (F *)tab;
    int main(void) { row *r = (*v)((row *)buf); printf("%d\n", (*r)[1]); return 0; }

clang `4`; parent rejects (DCC-E0906, array initializer list expected); head compiles, prints nothing.

    #include <stdio.h>
    typedef int row[3]; typedef row **Rpp;
    int x; int *px = &x; void *pp = &px;
    Rpp *v = (Rpp *)&pp;
    int main(void) { printf("%d %d\n", (int)(sizeof *v / sizeof(char *)), *v == (Rpp)pp); return 0; }

clang `1 1`; parent rejects; head `3 0`.

The same happens with `v = ...;` instead of an initializer (the parent rejects the assignment), with
`typedef Rp *T; T *v;`, `typedef cprow *T[2]; T *v;` (`cp cprow[2]`) and `typedef grid *Gp; typedef Gp *T; T *v;`.
In a random run of 688 single declarations over a second typedef, 32 were of this kind; all were this form.

Cause (from reading the code): in the parent the caller read the `*`, so parse_function_or_global() computed
pointer_over_array_typedef from the depths alone. A type holds two levels, so the depth of `T *` equals that of
T, the object was taken for an array, and any initializer or assignment was rejected. On the head the pointer
loop reads the first `*` too and sets pointer_over_array_typedef = 1 whenever the typedef has dimensions, also
for array_behind_pointer. The commit means to keep the parent's behaviour there.

Old fault or new: the value is an old one (BUG-323, BUG-370): the parent already gives it for `F *v[1]` and for a
local `F *v`, and see the results of `T a, *v` below. But the declaration alone at file scope was rejected by the
parent, so by the rule given this is new silent wrong code.

Suggested fix (not tried): for the first declarator of an array_behind_pointer typedef, compute
pointer_over_array_typedef after the loop from type_ptr_depth(), as the parent did. Side effect: the uses that are
right now (`v ? 1 : 0`, `v == p`, `sizeof v`) are rejected again, as on the parent.

In a list the parent already compiled it to the same wrong value: `Rpp a, *v = (Rpp *)&pp;` gives `3 0` on both
trees, and `F a, *v = (F *)tab;` prints nothing on both.

## 2. Not blocking: old faults that the parent hid by rejecting the declaration

`Fp *(*v)(row *) = get;` with `typedef int16_t (*Fp)(int16_t);`, called as `(*v(0))(3)`: clang `4`, parent rejects,
head `20154`. With an `int16_t` parameter in place of `row *` both trees print nothing, so this is BUG-323; the
parent rejected it only because the parameter's array leaked into the object (BUG-368).

## 3. Not blocking: an accident of the parent is gone

    typedef struct S { int16_t x, y; } St; typedef St srow[2];
    int16_t ibuf[24]; int k = 1;
    srow *v0 = (void *)(St *)ibuf, *v1;
    ... v1 = (srow *)ibuf; (int)((char *)(v1[k] + 2) - (char *)v1[k])

clang `8`, parent `8`, head rejects `v1[k] + 2`. `srow *v1;` alone rejects it on both trees. The parent had lost the
row: it loads a word from the array and uses it as the address, and the difference of two equal wrong addresses
is right. Literally this is "right on the parent, rejected on the head", but the head follows `T a; T b;` and no
use of the address itself was right on the parent. I count it as intended.

## Intended changes seen, no action

- `int *;` and `row *;` were accepted and are now errors, as in clang.
- `row (*p)[30000];` (over 64 KB) is now an error.
- `T (*v)(params)` alone, with an array typedef or a row pointer in the parameters, is now an object of the
  right size; the parent made it an array (`float *(*v)(Rp, Rp *)` took 6 bytes).
- `Fn a, *p, *q;` differs from separate declarations as on the parent (`Fn *p` first is a function, BUG-366).

## Tested

- All 1010 programs of tests/ and tests/known-bugs, with and without -gline, with -bank-api: assembly, messages and
  API file of both trees are identical, except the three new tests, bug366.c (messages) and tcapblk.c -gline, which
  passed my 20 s limit on both trees and was not compared.
- Assembly comparison (no emulator, uses filtered by clang: sizeof, steps, indexing, calls, dereferences; a function,
  a struct and a list follow each list to catch leftover state): 1900 single declarations; 2200 lists of 2 to 6 over
  38 base types with static, extern, const and volatile; 700 typedef lists; 900 seeds over a second typedef. Lists
  were compared with `T a; T b;` on the head and with the parent. Differences only for bases that are function
  typedefs or point to a row (the documented exceptions). A few such lists that differed from both trees were read,
  not run.
- `row (*p)[2]` in 12 spellings (extern, static, const, arrays of them, two bounds, in a list) against the same type
  written out: identical assembly for every use. `row (*f(int))[2]` is as on the parent.
- Run on the emulator: about 5900 programs, most of them random lists of 2 to 8 with initializers with casts,
  sizeof bounds, prototypes and definitions, and typedef lists. Only findings 1 to 3 remain after removing host
  artefacts (8-byte long, 32-bit int, 4-byte alignment) and faults that the declaration alone has on the parent.
- 59 hand-written programs: inline struct, union, enum and bit-field definitions, K&R parameters, implicit int,
  tentative and repeated declarations, designated initializers, compound literals, inline functions, headers after a
  list, typedefs in blocks, float, long and _Bool. None right on the parent and wrong on the head. In 13 the head
  rejects some expression or declaration; the parent rejects those programs too.
- About 750 invalid or random token sequences: no crash, hang or new fatal error.
- Compile time, lists of 500, 1000 and 2000 (objects, pointers, function pointers, prototypes, initializers): the same
  on both trees within 1 ms. A typedef list of 500 or more is rejected by both, so its time was not measured.
