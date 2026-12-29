BLOCKING

Reviewed: branch s6-types at 9abb9942 (BUG-349 included) against 7b7d199e. The
review began on 7617616c; every finding below was run again on 9abb9942. All
scratch is in ~/dcc-wt/cr7-scratch.

One finding blocks (1). It belongs to item 5: the fix of BUG-347 is incomplete,
and it makes programs wrong that the parent compiles right. The parent is right there
because it shares even more, and by luck (see the cause). The same fault on both builds
(2) hits much simpler programs. One guard in one function cured both in a trial.

## Finding against the change

### 1. BLOCKING, item 5: an outer variable takes the storage of its own closed inner one

    #include <stdio.h>
    void set(int *p) { *p = 5; }
    static void g(int n)
    {
        { int a; a = 1; { int a; set(&a); } }
        { int a; a = n; { int a = 58; } int u = a; printf("%d\n", a); }
    }
    int main(void) { g(3); return 0; }

clang `3`, parent `3`, branch `58`. Same with peep and without. Files:
h11/01.c and h9/01.c to 03.c; found as nbt_21x/n01163.c (seed 21).
Bisected on h9/01.c: right at e009d5c9, wrong from 3c2b2416 (BUG-347) on.

Cause, traced with prints in a copy of the source:

- `int a;` has no initializer, so no MIR object exists for the outer `a` when the
  block starts. The inner `int a = 58;` makes one.
- `int u = a;` is lowered after the inner block has closed. mir_get_object() asks
  mir_find_object() for the outer `a`. Its last loop (same stem, same type,
  `find_local(...) == NULL`) hands out the object of the inner `a`, because that is
  no longer in scope. The outer `a` lives around it, so they must not share.
- The overlap check of BUG-347 is only in mir_find_replayed_object(). This path does
  not go through it, and once the binding exists the check returns early.
- On the parent all four `a` end in one object, which then leaves the table because
  the address of one is taken; every access goes by name and is right. The branch
  rightly keeps the address-taken `a` apart, and so exposes the wrong pair.

Trial, in cr7-scratch/exp only: in the last loop of mir_find_object(), and in the like
loop of mir_get_object(), skip an object that is bound to a declaration with a
higher index than the one looked up (cr7_nested_user). With it all 22 programs of
h8 and h9 and both n01163.c and n01417.c print what clang prints. The suite, size, cycles
and compile time were not checked with it.

## Wrong on both builds, no entry found in compiler-bugs.md

### 2. The same fault without a neighbouring block (item 5)

    static void g(int n)
    {
        { int a; a = n; { int a = 58; } int u = a; printf("%d\n", a); }
    }

g(3): clang `3`, parent and branch `58`. Another form (h11/03.c):

    if (n) { int a; a = n; if (n > 1) { int a = 4; P(a); } char c = a; P(c); P(a); }

clang `4 3 3`, both builds `4 4 4`. It needs an outer variable without initializer, an
inner one of the same name and type with one, and then a declaration whose initializer
reads the outer one. This contradicts the CHANGELOG line of BUG-347 in spirit ("a nested
variable no longer shares storage with the enclosing one") although that line
names the neighbouring block. The trial guard cures it.

### 3. A sum is wrong after a block with a variable-length array

    static void g(int n)
    {
        int sum = 2;
        { char s[n + 5]; s[0] = 1; if (n > 3) sum++; else printf("2 "); sum += 1; }
        for (int k = 0; k < 2; k++) { for (int i = 0; i < 4; i++) sum += i; }
        printf("%d\n", sum);
    }

g(3): clang `2 15`, both builds `2 13`, with and without peep (h10/10.c). With one loop,
or with `char s[9]`, it is right. Cause not found. Two more programs of the sizeof
generator (rs/r0433.c, sz_32x/z00276.c) are wrong only in their final sum
and hold a variable-length array; I presume this fault, but their reductions drifted.

### 4. sizeof of an element through an array of pointers

    int32_t *t[2]; int8_t *p[2];   sizeof t[1][0]   sizeof p[1][0]

clang `4 1`, both builds `2 2`, for global and local arrays (h3/ap.c). `sizeof *t[1]` is right.

### 5. The BUG-349 fix does not cover every block variable (item: 9abb9942)

glw.c with -gline: `{ int a = id(3); ... } { int a; set(&a); { int a = id(5); ... } s += a; }`.
The middle `a` lives in the frame at -6 throughout, and the code reads it there. Both
builds print `@dcc-loc "_g" "a" -6 out 0`, and `frame -12`, the place of the inner `a`,
on line 15. No regression, but "each block variable has its own debug locations" in
CHANGELOG.md is not true for it. Code is not affected.

### 6. Rejected on both builds

- `struct G s; { int8_t (*s)[sizeof s.b] = 0; }`: DCC-E1001. A pointer to an array whose
  bound measures a member of the struct that it hides (the array form works now).
- `int8_t b[4], c[8], (*p)[sizeof c] = &c;`: DCC-E0201 for `c` (h5/j.c).
- In a block, a prototype `int8_t f1(int16_t a, char b[sizeof a]);`: DCC-E0201 (h5/d.c).

DCC_BIND_AUDIT=1 stops with `type bound=33 live=2` on 17 programs of set gb2, all
rejected by the parent, and right without the audit. Known and accepted.

## The diff of 9abb9942

mir_remove_object() joins two equal copies and is right as far as read: it lowers higher
binding numbers and sets removed ones to -1, which mir_find_object() then returns as
"no object". Work per removal grows by the number of bindings only. With and without -gline
the instructions are equal in 150 of 150 programs. Its new test passes.

## Documents

Rows of 334, 339, 341 to 347: the tests match clang on the branch with and without
peep, and all fail on the parent; baselines equal clang. All 40 programs in
tests/known-bugs still fail on 7617616c without peep; bug316.c is right with peep.
40 sections, 40 table rows. BUG-321 is in the CHANGELOG now. The two CHANGELOG lines that
claim too much are those of BUG-347 (finding 2) and BUG-349 (finding 5).

## Tested

Method: .mac of branch and parent compared (no peep stage); programs that differ or that only
the branch accepts were built and run against clang with address and undefined
sanitizers, peep on and off. Programs with equal .mac were not run, so faults of both
builds are only found by chance. The differing programs were all run; of those that only
the branch accepts, about 350 (the first of each set) and not the rest.

| Set | Commit | Programs | Differ | Only branch accepts |
|---|---|---|---|---|
| nb.py 11, 12 (own, nested blocks) | 7617616c | 5000 | 9 | 0 |
| nbt.py 21 to 24 (own, one or two names) | 7617616c | 10000 | 248 | 0 |
| nba.py 51, 54 (own, address taken, pointer parameter) | 9abb9942 | 5000 | 58 | 0 |
| nba.py 53, compared with -gline | 9abb9942 | 1500 | 21 | 0 |
| nbt.py 52 | 9abb9942 | 2500 | 67 | 0 |
| sz.py 31, 32 (own, sizeof of many operands) | 7617616c | 3000 | 176 | 367 |
| sz.py 55 | 9abb9942 | 1200 | 78 | 151 |
| gsc3.py 771 | 7617616c | 1200 | 150 | 139 |
| gen_hid.py 772 | 7617616c | 1200 | 166 | 154 |
| gen_hid.py 56 | 9abb9942 | 1200 | 144 | 142 |
| gb2.py 41 | 7617616c | 1500 | 12 | 237 |
| tests/*.c | 9abb9942 | 928 | 9 | 4 |

No set holds a program that only the branch rejects. Only n01163.c was right on the
parent and wrong on the branch. The 13 test programs that differ are right on the
branch and wrong or rejected on the parent.

- Not finished: gsc3.py on 9abb9942 was stopped. The sets of 7617616c were not
  repeated as they were; 9abb9942 got new seeds.
- By hand: about 100 programs on sizeof, hidden names and shared storage.
- Options: 23 differing programs with -fstack-check, peep on and off, all right; 100
  programs each with -fstack-check, -c, -g and -fno-narrow only compiled, none rejected.
- Compile time, eight shapes, 25 to 400 blocks, enumerators or uses, nesting to 60:
  equal to the parent within 0.02 s (400 blocks: 0.25 s against 0.25 s). No added growth.
  The three shapes that hit the MIR limit at 200 or 400 do so on both.
