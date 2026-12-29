BLOCKING - 2806962f (with 9657271b; parent for comparison: main 5ab2f434)

Both findings of the first review (s6nar-review.md) are repaired, in every variant tried. One more
fault of the same family is left: the two rules for counting loops do not ask whether the counter is
`shared`. Valid programs are right on main and wrong on the branch, with and without dccpeep.
It was in 444fea0c too; my first review missed it.

## BLOCKING: a loop counter that something else changes during the loop

`for (m = 0; m < K; m++)` proves m <= K, and `while (m--)` or `while (--m)` proves that m is not negative in the
body, because the body has no write to m. narrow_is_shared() is asked only for the facts, not for these two
rules. A static counter changes in a recursive call:

    #include <stdio.h>
    int f(int n)
    {
        register int r;
        static int m;
        int k;

        if (n == 0) {
            m = k = 255;
            return k;
        }
        for (m = 0; m < 20; m++)
            if (n == 2)
                f(0);
        r = m;
        return r;
    }
    int main(void) { printf("%d\n", f(2)); return 0; }

| Program | clang | main | branch | branch, dccpeep |
|---|---|---|---|---|
| the one above (f/c1.c) | 256 | 256 | 0 | 0 |
| static m, `m = 5; while (m--) { if (n) f(0); r = m; if (n) break; }` (f/c3.c) | -1 | -1 | 255 | 255 |
| volatile m, `m = 5; while (m--) if (setjmp(b)) { a[1] = m; return a[1]; }  longjmp(b, 1);` (f/c2.c) | -1 | -1 | 255 | 255 |

No setjmp is needed for the first two. The same with `while (--m)`, `int a[2]` in place of `r`, a static of a nested
block, an int8_t static, a call of a helper that calls f again, and `for (m = 0; m < 20; m++)` with a setjmp in the body.
Main is right because something else in the function stops its proof: the chain `m = k = 255`, or in c2.c and c3.c
`k = 9; k--; r = k - 7;`. With a plain `m = 255;` and nothing else main is wrong too.

Suggested fix: refuse both rules for a shared counter, except an unsigned byte or a _Bool, whose type bounds it.

    /* Can the counter change behind the loop's back, so that a step leaves the range? */
    static int narrow_counter_is_open(const struct NarrowGroup *g, int idx, const struct AstNode *counter)
    {
        const struct Sym *symbol = ast_ident_symbol(counter);

        return g->shared[idx] && (symbol == NULL || !narrow_dep_is_unsigned_byte(symbol, 0));
    }

- AST_FOR: add `!narrow_counter_is_open(st->group, idx, stmt->c->a) &&` to the condition of inc_bounded.
- AST_WHILE: add `narrow_counter_is_open(st->group, narrow_group_index(st->group, dec_name), stmt->a->a) ||` to the
  condition that refuses (beside narrow_name_modified_in).

Tried in the scratch copy /home/dave/dcc-wt/scratch-rv-s6nar/fix: all these programs are right, also those that
main gets wrong, and all 951 files in tests/ give the same code as on the branch.
The three programs should go into a test (tnaralia.c fits).

## The repaired findings

Right on the branch: the address of a byte taken before the window, after it, in an enclosing loop (body, for clause,
while and do condition), through goto and switch, by a macro before and after the block (one that hides the name, one
that closes the block, one that holds the whole block, one that pastes the name), in a struct member, an array of
pointers, through casts to char * and to uintptr_t, in an inlined function; `uint8_t b[2]` as the source by b[1], *b
and an int between; members declared inside the window (address in a declaration, a statement, a nested block,
a compound literal, a call, after a goto back); a register int and an array in a for declaration, and a byte
declared by the for. setjmp with a volatile local outside a loop is right too.

## Compile time: a constant factor, confirmed

The new scan reads a number of bytes that grows 4 times per doubling (counted in an instrumented copy), so by itself
it is quadratic for n locals and n blocks. Main grows as fast in all those shapes, so the ratio stays level.
User seconds, main / branch:

| Shape | 100 | 200 | 400 | 800 |
|---|---|---|---|---|
| your shape, second run | 0.147/0.104 | 0.129/0.217 | 0.591/0.935 | stops, too large |
| the same without a decrement | 0.039/0.045 | 0.149/0.166 | 0.274/0.350 | 1.076/1.372 |
| the same with 1000 characters of comment per block | 0.073/0.087 | 0.199/0.266 | 0.777/1.053 | 3.065/4.271 |
| a byte and a block inside a block of its own | 0.040/0.049 | 0.124/0.159 | 0.448/0.591 | - |
| n functions with one such block | 0.087/0.164 | 0.166/0.313 | 0.333/0.623 | - |
| n byte parameters | 0.027/0.028 | 0.090/0.091 | 0.655/0.666 | - |

Bytes read in your shape: 1.5, 6.0, 24 and 96 million. The largest factor is 1.9 (n functions, linear on both). Little
of it is the scan, which reads 27 KB there: with -fno-narrow the branch is as fast as main, so it is the cost of proving and
using a narrowing that main does not make. One byte used by all blocks, 5 and 7 bytes per block, and flat registers:
at most 1.3, apart from times under 0.1 s.

## Not blocking

- No other existing test changes: of 951 files 945 have the code of main (without dccpeep). The others are tcaslv and tqsort,
  both approved, with the sizes of 444fea0c, and the new tests tlateext, tnarelem, tnarflow and tnarname.
- No program that main accepts was rejected, and nothing crashed.
- Two loops with an int8_t counter that a call sets to 127 did not end on the host, so they gave no result.

## What was run

- By hand: 47 functions for the address and setjmp cases (k1.txt), 18 and 17 for shared counters (k2.txt, k3.txt),
  and h1, h7 and h8 of the first review again. k1 and k2 also with dccpeep.
- New generator gen8.py: gen7 with address-taken bytes, pointers that move, static and volatile members, recursion,
  and a narrowed object in a block inside a loop. Seed 801, 300 programs: 190 right on both, 79 repaired, 30 with no
  result on the host, 1 invalid. 60 of them also with dccpeep: none worse.
- gen7 706 and 707, 200 each: 214 right on both, 150 repaired, 33 with no result on the host, 3 wrong on both: two
  use uint16_t arithmetic and are right with int32_t, one is invalid.
- gen3 971: 185 right on both, 15 repaired. gen5 604: 200 right on both. gen6 622: 164 and 36.
- The two invalid programs read a local whose initializer a case label skips. No random program is right on main and wrong on
  the branch; the shared counters were found by hand. gen8 calls the function again, but seldom from a loop over a static.

Not tested: the test suite, prepush, other hosts, a sanitizer build, separate modules, h2 to h6, h9 and h10 again (you ran them).

Programs and scripts: /home/dave/dcc-wt/scratch-rv-s6nar/s (`python3 multi.py k2.txt [-p]`, scan.py for the times).
