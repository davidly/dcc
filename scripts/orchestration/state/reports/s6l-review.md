NON-BLOCKING - 14e516f2 (parent 2e58fbb2)

No program was found that is right on the parent and wrong, rejected or crashing on the branch.
Own builds of both commits were used (worktrees rv-s6l, rv-s6l-p, now removed); the first
runs used the compilers in s6b and s6, which were rebuilt from rebased commits during the review.
`git diff 14e516f2 f7f1fb95 -- src tests` was empty.

## Finding 1: valid narrowing is lost (new, 12 to 26 % slower in small loops)

`narrow_is_byte_safe_impl` tests `init_over_byte` before the type of the name, so an unsigned
byte with an initializer now blocks the proof although no value of it can exceed 255.
Before this commit `narrow_dep_is_unsigned_byte` accepted it.

    static int count(uint8_t *p)
    {
        uint8_t v = p[1];
        int sum = 0;
        int a[40], i;

        for (i = 0; i < 40; i++)
            a[i] = v;
        for (i = 0; i < 40; i++)
            if (a[i] == 6)
                sum += a[i];
        return sum;
    }

| Source of the value | Parent | Branch (whole program, peephole on) |
|---|---|---|
| `uint8_t v = p[1];` | 34,415 cycles | 38,613 cycles |
| `uint8_t *v = p;` read as `v[1]` | 34,035 | 40,753 |
| `int v = 'a' - 91;` | 31,039, 1664 bytes | 39,061, 1792 bytes |

The same loss: `uint8_t e = 2 + 3`, `uint8_t e[2] = {1, 2}`, `_Bool e = n`, also in a nested block
(`{ uint8_t e = n; r = e; }`, there by `ast_decl_span_may_write`, which knows no type).
Suggested fix for the first group: ask `narrow_dep_is_unsigned_byte` before `init_over_byte`.
Constants of more than one token, and character constants, are not accepted either (third row):
`2 + 3`, `(5)`, `'a'`, an enumerator, `sizeof`, `{1, 2}`. A nested `int r = 700;` that hides the
narrowed `r`, and an outer enumerator over 255 that a local hides, also stop the narrowing.
No test of the repository gets slower or larger.

## Finding 2: many forms are still narrowed wrongly (parent has every one)

BUG-374 closes the initializer and enumerator forms, not the class. The walk ignores every
statement and expression it does not know instead of refusing it. Each line gives a wrong value
on both compilers; `r` is `register int r`, `a` is `int a[3]`.

    do { r = 300; } while (0);                 do-while is not walked
    switch (n) { case 1: r = 300; break; default: r = 5; }
    if (n) goto x; n = 2; x: r = 300;          a labelled statement
    x = r = 300;                               a chained assignment
    r = 1, r = 300;                            comma, also in a for step
    if ((r = 300) > n) n++;                    also while and for conditions
    n ? (r = 300) : 0;   n && (r = 300);   id(r = 300);   return (r = 300) + n;
    a[1] = 255; a[1]++;                        also a[1]-- and --a[1] from 0
    x = 5000; y = 9; a[1] = x / y;             x is trusted to be a byte
    x = 700; a[1] = 0 + x;                     the same
    m = 1000; while (m > 9) { r = m - 5; m = 3; }   the lower bound is used as the upper one
    x = 5; r = x * x * x * x;                  the bound overflows the host int
    r = 0xFFFFFFFFUL;   r = 0xFFFF0100UL;      the literal is cut to a host int
    int x; x = 7; { int a[3]; again: a[1] = x; if (x == 7) { x = 700; goto again; } return a[1]; }

The host overflow is undefined behaviour at dcc_array_narrow.c:216. Refusing in the `default`
cases of `narrow_walk_stmt` and `narrow_walk_bare_expr` when the tree writes a group member
would close most of the list. The changelog text of BUG-374 should not read as if the class is closed.

## Finding 3: a block extern defined later stops the compiler (parent too)

    int f(void) { register int r; { extern int late; r = late; } return r; }
    int late = 700;
    int main(void) { return f() != 700; }

"dcc: fatal: internal: function has more locals than its frame scan counted". The same with
`int r[2]`, and with the extern in the outer block. Likely cause (not traced): the frame scan does not know
`late` yet and narrows, the later pass knows it and does not. So the look-ahead still
answers differently between passes in this form.

## Finding 4: a const local takes the value of a hidden enumerator (parent too)

    int main(void)
    {
        enum { y = 780 };
        int s = 0, e = 69;
        if (e) { int y = e; if (e) { const int b = y % 7; s += b; } }
        printf("%d\n", s);
        return 0;
    }

Prints 3 (780 % 7), right is 6. Without `const` it is right. Not about narrowing.

## Notes

- 9d16d505 says "No generated program changes". True for the 942 tests, not in general: 39 of 600
  random struct programs differ. In the first 300, 19 differ: 5 are smaller (up to 23 instructions), 14 have
  the same instruction count and none is larger. No result changed.
- `struct A *p = &a, *t[2] = { &a, &b };` at file scope and then `t[1]->x` is rejected or read
  wrongly by both; probably the recorded BUG-369.
- Misplaced comments: "Copy the parser globals the install reads" now stands above
  `decl_init_over_byte`, and "Only the statement the generate pass replays" above the probe session.
- `sizeof(enum { K = 900 })` in a statement is rejected by both, with one message less on the branch.

## Compile time

Seconds, best of two, for 100, 200 and 400 locals:

| Shape | Branch | Parent |
|---|---|---|
| plain ints | 0.103 0.470 2.370 | 0.093 0.420 2.081 |
| register ints | 0.145 0.694 3.867 | 0.118 0.548 2.956 |
| one declaration | 0.064 0.296 1.513 | 0.056 0.244 1.174 |
| ints from an initialized int | 0.121 0.508 2.348 | 0.106 0.440 2.003 |
| ints and block externs | 0.238 1.220 6.891 | 0.201 1.068 6.140 |

Both grow by about 5 per doubling, so the class is the same; the branch is 12 to 31 % slower
at 400. Arrays, arrays of arrays, nested blocks, enumerators, structs, for loops and long
initializers (50, 100, 200) are within 10 % or so of the parent.

## What was run

- Generated code of 942 tests: 940 equal; only the two new tests differ.
- The 680 narrowing forms: 57 differ, 48 are repaired, 9 right on both; with the peephole
  optimizer all 680 are right on the branch.
- 11 runs of 300 random programs of nested declarations, and 3 runs of 300 that add the forms of
  finding 2. Each program with other code than the parent was run against clang: none is
  right on the parent and wrong on the branch; about 50 to 80 per run are repaired.
  Two of these sets were also run with the peephole optimizer: the same.
- 790 crossings of 79 later declarations (arrays of arrays, structs, function pointers, unions,
  typedefs, variable length arrays) with 5 wrongly narrowed forms: equal code for all, so the
  better typed look-ahead does not expose more programs to finding 2.
- 600 random struct programs (conditional, comma, chained, volatile, returned, inlined).
- 35 programs that call undeclared functions, clang in C89 mode: equal code for all.
- About 180 programs by hand for enumerators, hiding, externs, statics and initializers.
- A build with address and undefined-behaviour sanitizers over about 1750 programs: one report,
  the overflow of finding 2.

Random programs with equal code on both compilers were not run against clang.

## Not tested

The test suite, prepush, census counts ("102 compiles", the kernel views), `-g` output,
other hosts, separate modules, and undeclared functions that are defined later with a type
other than int.
