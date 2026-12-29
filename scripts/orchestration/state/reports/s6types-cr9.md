BLOCKING

Reviewed: branch s6-types at fa29ae7d, one commit on 46e0dee2, against 7b7d199e. All
results below are for fa29ae7d. Scratch is in ~/dcc-wt/cr8-scratch.

One finding blocks (1): the second half of finding 1 of review 8 is still there. The first
half (three-level pointers) is fixed. Nothing else is right on the parent and wrong or
rejected on the branch.

## Finding against the change

### 1. BLOCKING, item 1: sizeof of a two-byte row behind an array of pointers to arrays

    #include <stdio.h>
    char (*q[2])[2];
    int main(void)
    {
        printf("%d\n", (int)sizeof q[1][0]);
        return 0;
    }

clang `2`, parent `2`, branch `1`, with peep on and off (q/e.c, unchanged from review 8).
The size also reaches bounds and enumerators (q/j.c):

    char (*q[2])[2];
    enum { K = sizeof q[1][0] };
    char d[K + 1];
    printf("%d %d %d\n", (int)sizeof q[1][0], (int)sizeof d, (int)(6 / sizeof q[1][0]));

clang `2 3 3`, parent `2 3 3`, branch `1 2 6`.

Cause: the new condition relies on `s->pointee_dim_count > 0`. In dcc_func.c that field is
set only for a pointer to an array typedef (`pointer_over_array_typedef`, the two assignments
near lines 4220 and 4302). A row written in the declarator, `(*q[2])[2]`, leaves it 0, so the
symbol looks like `char *q[2]`. The typedef form `R2 *q[2]` is right now, except in a
compound literal: `sizeof ((R2 *[3]){0})[1][0]` is 1 on the branch, and 2 on the parent and
in clang.

Which declarators: element pointer of depth 1, a written row of 2 bytes in total and an
element of 1 byte. Found with char, signed, unsigned and const char, _Bool, a one-byte
struct, a const pointer, and the rows `[2]`, `[2][1]` and `[1][2]`. Wrong at file scope, in a
block, for a static, in a nested block, in an enumerator, in a local and a global bound, below
a hidden name, and in an inlined function that reads the global. Five spellings: `v[1][0]`,
`(v[1])[0]`, `0[v[1]]`, `v[E1][E0]`, `(v[1][0])`. Array parameters are the same on both.

For rows of any other size both builds are wrong (BUG-355), but the branch now gives the
size of the innermost element where the parent gives 2.

Why szm.py did not show it: its rows are `[5]` and `[2][5]`, whose size is never 2, so the
parent is never right there. The new lines of tbug351.c have no such case either: `c` there is
`int32_t *(*c[2])[1]`, of depth 2.

Direction for a fix (not tried): let the declarator parser record that a row was written, or
set pointee_dim_count for it, and let the symbol of a compound literal carry the same. Until
then an element with a lost row cannot be told from a plain pointer at this place.

Weight: reading elements through such arrays is rejected on both builds (BUG-356), so real
programs will rarely hold this. It is blocking by the definition given.

## Wrong on both builds, not blocking, not found in compiler-bugs.md

### 2. The bound of a variable-length array reads the array itself, not the variable it hides

    #include <stdint.h>
    #include <stdio.h>
    int16_t f(int16_t n) { int16_t a = n; { int8_t a[a + 2]; a[0] = 1; return (int16_t)sizeof a; } }
    int main(void)
    {
        for (int16_t i = 1; i < 4; i++) printf("%d ", f(i));
        return 0;
    }

clang `3 4 5`, both builds `2 4 6` (q/k.c, first column). The storage has the wrong size as
well: with five such functions in one program (q/l.c: `a[a]`, `int32_t a[a + 2]`, a hidden
parameter `n[n + 2]`, `a[a * 3 + 1]`) both builds print sizes like -320 and -959 and then
characters without end. BUG-335 is near, but names only a bound that measures the array with
sizeof.

## My earlier findings, run again

- Review 8, 1(a), three-level pointers (q/i.c): right now, as on the parent.
- Review 8, 1(b), rows (q/e.c): still wrong, finding 1 above.
- Review 8, 2 to 4: unchanged on both builds, now BUG-355, BUG-357 and BUG-356.

## Documents

- BUG-355 to 357: the reproducers fail on both builds as described, and the baselines equal
  clang. 46 sections and 46 table rows.
- tbug351: the branch prints what clang prints and the baseline holds; the parent does not.
- The new texts of BUG-351 in CHANGELOG.md and compiler-bugs.md are true.
- The message of fa29ae7d is not: it says that `q[1][0]` for `char (*q[2])[2]` keeps the size
  of a pointer. It is 1.

## Tested

- tab.py (my own table, not szm.py): 100 declarators x 86 expressions. The truth comes from
  clang for a target with 16-bit int and pointers. Expressions that clang rejects for a
  declarator are left out. Contexts: file scope, block, nested block that hides a name, static,
  enumerator, local bound, global bound, hidden name in two levels, array parameter, inlined
  function reading a global, inlined function with the parameter, compound literal. That is about
  3000 valid cases in each of the 12 contexts. The declarators hold 1 to 3 stars, rows,
  typedefs of pointers, arrays, rows and functions, void *, function pointers, structs, unions,
  enums, members and arrays of structs.
- 24 more declarators with small rows and one-byte elements, in three contexts.
- In both tables the only cases right on the parent and wrong on the branch are those of
  finding 1. The branch corrects 149 cases in most contexts, 125 in compound literals and none
  for parameters. Many cases are wrong on both (lost levels and rows); I did not sort them all
  against the open bugs.
- The value in the table is read from the .mac as the largest constant loaded in the function.
  The findings above were confirmed by running programs.
- 10 programs by hand for hidden names, enumerators against types and variables, bounds that
  measure what they hide, late first use of outer variables, goto, loops, inlined functions,
  register, volatile and static variables, updates after joins in functions with
  variable-length arrays. None is right on the parent and wrong on the branch. Differences from
  clang come from the host's int, BUG-318 and finding 2.
- 3500 generated programs, new seeds:

| Set | Programs | Differ | Only branch accepts |
|---|---|---|---|
| sc.py 4001 | 700 | 162 | 0 |
| ph.py 4002 | 700 | 52 | 0 |
| nbt.py 4003 | 500 | 48 | 0 |
| nba.py 4004 | 300 | 19 | 0 |
| sz.py 4005 | 400 | 27 | 60 |
| gsc3.py 4006 | 300 | 37 | 38 |
| gen_hid.py 4007 | 300 | 39 | 41 |
| gb2.py 4008 | 300 | 1 | 48 |

  All that differ or are new were run against clang, branch with peep on and off. 20 of sc.py
  were dropped by the host sanitizers. The rest are right on the branch, and none is rejected by
  the branch alone. 8 of gb2.py stop under DCC_BIND_AUDIT=1 only, known and accepted.
- Not done: the test suite, size and cycle checks. Compile time was not measured again: the
  commit adds three comparisons.
