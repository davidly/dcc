NON-BLOCKING ONLY

Reviewed: branch s6-types at e9a3614f against 7b7d199e. Stopped early on request
of the coordinator (the branch has moved on). Host: this machine, ntvcm, clang
with address and undefined sanitizers. All scratch is in ~/dcc-wt/cr6-scratch.

The verdict rests on two judgements, so check them:
- Finding 1 is a valid program that is right on the parent and wrong on the
  branch. I do not count it as blocking, because the parent is right only where
  two of its errors cancel; the fault that remains is older. Read literally, the
  definition of BLOCKING ("wrong code that the change adds") would include it.
- 235 programs that the parent rejects compile on the branch and print a wrong
  result (finding 2). Every one that I reduced to a usable program has a fault
  the parent has too, but most are not reduced.

## Findings

### 1. Pointer difference from a stepped row: right by luck before (BUG-338 fix)

    #include <stdio.h>
    #include <stdint.h>
    static void go(int z)
    {
        int8_t m[2][2] = { { -40, -39 }, { -38, -37 } };
        printf("%d ", (int)(((&m[1])[0] + (z + 1)) - ((int8_t *)m)));
        printf("%d\n", (int)(((&m[1])[-1] + (z + 1)) - ((int8_t *)m)));
    }
    int main(void) { go(0); return 0; }

clang `3 1`, parent `1 1`, branch `1 0`. Same with and without peep.
Both builds appear to divide the difference by the size of a row (first value: 3 / 2).
On the parent `(&m[1])[-1]` also stepped by an element (BUG-338), and
(2 - 1 + 1) / 2 is 1 by chance; now the step is right and (2 - 2 + 1) / 2 is 0.
`(m[1] + (z + 1)) - (int8_t *)m` is right on both. The division was not traced in
the source. I found no entry for it in compiler-bugs.md: BUG-332 is about
variable-length arrays only. One program in 1583 differing ones (a1s/g02592.c).
Values above are from x1/a.c, which prints two more differences.

### 2. Programs newly accepted by the BUG-319/320 fix that run wrong

Parent: rejected. Branch: accepted, wrong output. 192 of 599 in set b1, 43 of 794
in set b2, both without peep or with peep; one more (b1s/b01070.c) is right
without peep and wrong with it.

2a. Cause found by reduction, on the parent too, no entry found in compiler-bugs.md:
an enumerator used in the initializer of its own declaration, where it hides an object of
an enclosing nested block, reads that object.

    #include <stdio.h>
    static void go(int n)
    {
        if (n > 0) {
            int d = -239;
            {
                enum U { d = 6 } c = d;
                printf("%d %d\n", (int)c, (int)d);
            }
            printf("%d\n", d);
        }
    }
    int main(void) { go(2); return 0; }

clang `6 6 / -239`, parent and branch `-239 6 / -239`.
All 14 of the 16 sampled b1 programs whose reduction finished have this shape.
Two of them, rwb00426.c and rwb03589.c, are still rejected by the parent when
reduced: there the change turns a rejection into wrong code (rwb03589.c: clang
`| 3`, branch `| 2`).

2b. Reduced, on the parent too, cause not found: rzb04096.c.

    #include <stdint.h>
    #include <stdio.h>
    static void go(int n)
    {
        int i, sum = 0;
        if (n > 0) {
            register int c;
            c = -5;
            int8_t f3(int32_t);
            for (i = 0; i < 1; i++) {
                int c;
                for (c = 0; c < 6; c++) sum += c;
            }
            printf("%d ", (int)f3((c) & 7));
        }
        {
            enum V { e = 2 } c = 2, a[e];
        }
    }
    int8_t f3(int32_t q) { return (int8_t)(q - 3); }
    int main(void) { go(2); return 0; }

clang `0`, parent `3`, branch `3`. The file itself has no `return 0;`.

2c. NOT REDUCED, cause unknown:
- set b2, generated without the shape of 2a: 42 of 43 (b2.out lists them). A
  second reduction (b2s/b04481.c) ended in a program that prints an address, so
  it says nothing about its original.
- set b1: the 178 not reduced; the generator makes the shape of 2a often, but
  that it explains them is an assumption.
- b1s/b01070.c, wrong only with peep. This one points at dccpeep and deserves a look.

### 3. DCC_BIND_AUDIT=1 stops on newly accepted programs (BUG-319/320 fix)

`bind audit: ... type bound=33 live=2` or `bound=2 live=33`: the bind pass and the
replay disagree on narrowing. Set b2: 118 and 5 programs; b1: 80 and 3. Without the
audit (and with peep) 137 of these 206 print the right result, 66 do not and 3 are
rejected; the 66 are in finding 2. Whether the disagreement causes any of them is
not known. One wrong program has bound=2 live=33 (in b1.out, not reduced).
The parent has both kinds. bound=33 live=2:

    static void go(int n)
    {
        int i, sum = 0;
        switch (n) { case 2: {
            int c;
            if (n > 0) {
                enum T { c = 4 } e = c, a[c];
                for (i = 0; i < 4; i++) a[i] = c;
            }
        } }
    }
    int main(void) { return 0; }

bound=2 live=33: hand2/a.c (an outer typedef `e`, `int d[4], e, b[2]; register int c;`
and an inner block with `int b[sizeof(struct V { ... })]`); both builds stop with the
audit and print the right result without it. bound=2 is the direction to worry
about, as the code is then built for int and the storage is a byte; no reduced program
shows it giving a wrong result.

### 4. CHANGELOG.md has no line for BUG-321

It lists 319, 320, 326 and 338. The `&*a` fix is only in compiler-bugs.md.

## Documents otherwise

The four rows of fixed bugs are true: tbug321, tbug326, tbug338 and tprobenb match
clang on the branch, with and without peep, and fail on the parent. The reproducers
of 316 to 318, 322 to 325, 327 to 337, 339 and 340 all still fail on the branch
without peep, and all baselines from 302 on equal the output of clang. bug316.c
prints the right value on the branch with peep; I did not run the parent with peep.
The prose of each section was read, not tested beyond its reproducer.

## Tested

.mac comparison, version line ignored, no peep:

| Set | Programs | Same | Both reject | Differ | Only parent rejects | Only branch rejects |
|---|---|---|---|---|---|---|
| tests/ | 917 | 911 | 1 | 4 | 1 | 0 |
| tests/known-bugs | 42 | 25 | 17 | 0 | 0 | 0 |
| cr4 and cr5 programs | 105817 | 56969 | 47697 | 1020 | 131 | 0 |
| a1, address expressions | 9000 | 5430 | 1987 | 1583 | 0 | 0 |
| a2, the same with -g -fstack-check | 3000 | 1816 | 638 | 546 | 0 | 0 |
| a3, struct member arrays | 1813 | 1595 | 218 | 0 | 0 | 0 |
| v2, variable-length arrays | 2500 | 1729 | 293 | 478 | 0 | 0 |
| b1, nested blocks | 4000 | 3336 | 85 | 0 | 579 | 0 |
| b2, nested blocks | 5000 | 4129 | 111 | 0 | 760 | 0 |

The tests/ program outside the four new ones that differs is tstdc.c, in one line
that holds the version. The 20 programs of b1 with a different message on each
build stop on the branch at a parenthesised enumerator that hides a typedef
(BUG-327); the 34 of b2 were not looked at one by one.

Run against clang (branch without peep and with audit, branch with peep, parent
without peep):
- a1, 1583: 1528 right on the branch (1098 wrong on the parent), 54 wrong on
  both, 1 is finding 1. Several of the 54 are my own program: its sum of `long`
  values depends on a 16-bit int. The rest were not reduced.
- v3 (v2 with all bytes set), 478: all right on the branch, 197 wrong on the parent.
- old programs, 1151: 1091 right on the branch (448 wrong and 121 rejected on the
  parent), 48 wrong on both, 12 not valid for the host. The 48 were not looked at.
- b1, 599: 386 right on the branch with peep. b2, 794: 717. The rest are above.
- with stack check: 200 of a1, 150 of v3, 100 of b2; no program that is right on
  the parent is wrong on the branch.
- 6 programs written by hand for shadowed tags, functions, enumerators and `&*`:
  right on the branch, also accepted with -g, -c and -g -fstack-check under audit.
Not run: the 546 differing programs of a2. Not done: scripts/rpy.sh and
scripts/check-compile-scaling.py.

Compile time: 20 shapes at three sizes each (many, nested and wide inner blocks
with enum, struct, function and plain declarations, many arrays, index chains, `&*`
steps, far variable-length arrays). Where both builds accept the program the times
agree within 0.02 s. The function shapes the parent rejects cost the same as their
plain forms (100 arrays: 0.25 s on both). No added superlinear growth seen.

By reading: the far read of BUG-326 uses DE, which the offset code before it already
overwrites at such distances; look-aheads run in their own arenas, where nothing is
bound, so the single saved state is enough.
