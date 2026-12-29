BLOCKING - 444fea0c (with c80706cd; parent for comparison: main 5ab2f434)

Two kinds of valid programs are right on main and wrong on the branch, with and without the
peephole optimizer. Both are facts that live too long: c80706cd keeps "m is at least 8" after
`m = 9; m--;`, where main forgets it, and something that the walk does not see writes `m` in between.
All findings of reviews 2 and 3 are repaired, and no close variant of them fails. BUG-376 and BUG-379
are repaired in every form tried.

## BLOCKING 1: the address of a byte was taken before the narrowed object was declared

    #include <stdint.h>
    #include <stdio.h>
    int f(void)
    {
        uint8_t m;
        uint8_t *p = &m;
        register int r;

        m = 9;
        m--;
        *p = 1;
        r = m - 5;
        return r;
    }
    int main(void) { printf("%d\n", f()); return 0; }

| clang | main | branch | branch, dccpeep |
|---|---|---|---|
| -4 | -4 | 252 | 252 |

The escape scan reads only the text after the declaration of `r`, so it does not see `&m`.
narrow_dep_has_unseen_write looks at the text before it, but returns at once for an unsigned byte: the
type bounds the value. That is enough for the size, not for a fact. The same fault with:
- a parameter: `int g(uint8_t m) { uint8_t *p = &m; register int r; m = 9; m--; *p = 1; r = m - 5; ... }`
- `int a[3]` and `a[1] = m - 5` in place of `r`; a call `z(p)` in place of `*p = 1`; `p` in a struct
- `while (m > 6) { m--; *p = 1; r = m - 5; }`, and the write in an `if` or a loop
- `m = 9; m--; *p = 0; r = m; while (--r) ...` (the loop runs from 0, which is -1, then 255)
- through a second name: `k = m - 5; r = k % 7;`

Without a decrement (`m = 9; *p = 1; r = m - 5;`), and with `for (m = 9; m > 6; m--) { *p = 1; r = m - 5; }`,
main is wrong too. A static or global byte is right: it is `shared`.

## BLOCKING 2: longjmp brings back a volatile local that was changed after setjmp

    #include <setjmp.h>
    #include <stdio.h>
    jmp_buf b;
    int f(void)
    {
        register int r;
        volatile int m;

        r = 0;
        m = 9;
        m--;
        if (setjmp(b)) {
            r = m - 5;
            return r;
        }
        m = 3;
        longjmp(b, 1);
        return r;
    }
    int main(void) { printf("%d\n", f()); return 0; }

| clang | main | branch | branch, dccpeep |
|---|---|---|---|
| -2 | -2 | 254 | 254 |

A volatile local has a defined value here (C89 7.6.2.1). setjmp acts as a label, but the walk
does not treat it as one. The same with `int a[3]`, with the longjmp in another function, and with `setjmp(b);` as
a statement. Without the decrement, with `x = m--;`, and with the setjmp inside `for (m = 9; m > 6; m--)`
main is wrong too. This form is rare; the first is ordinary C.

## Suggested fix (both)

Set `shared` for a member also when
1. its symbol is volatile, or
2. it is a parameter, or a local declared before the window whose name occurs between its declaration
   and the window (narrow_scan_text, as narrow_dep_has_unseen_write does for the other types).

    group.shared[checked] = symbol != NULL &&
        (... || type_is_bool(symbol->type) || symbol->is_volatile ||
         symbol->storage == SC_PARAM ||
         (symbol->decl_pos > 0 && win->start > symbol->decl_pos &&
          narrow_scan_text(name, symbol->decl_pos, win->start, &depth, 0, 0) != NARROW_TEXT_NONE));

I tried this in a scratch copy (/home/dave/dcc-wt/scratch-rv-s6nar/fix): all programs of both findings are right,
also those that main gets wrong, and the code of all 950 files in tests/ is the same as on the branch. To refuse
a scope that calls setjmp would be stricter, and would also cover a jump back into a counting loop.
Please add the two programs to a test (tnarflow.c fits).

## Not blocking

- No other existing test changes (code compared, without dccpeep): of 950 files 944 have the same code. The others are tcaslv
  (2386 against 2104 instructions) and tqsort (2168 against 2155), both approved, and the new tests tlateext,
  tnarelem, tnarflow and tnarname (these four are right only on the branch, or new).
- Compile time: no worse class. Work grows with the depth of nesting, which the parser limits to about 100. Factors against
  main are 0.3 to 1.4 for sizes 50 to 400 (some to 800) in 40 shapes: many ints, registers, arrays, writes, blocks,
  declarations, loops, labels, switches, else chains, compound literals, chains. The largest, 1.4, is a
  function with groups of 15 dependent registers (3.4 against 2.4 s at 400); a second run at 100 and 200 gave 1.05.
- No program that main accepts was rejected. DCC_BIND_AUDIT=1 gave no message and nothing crashed.
- Wrong on both and not caused by narrowing (the same result with -fno-narrow): i6.c of the
  earlier hand cases (gen3 902, 320 expected, 263 with narrowing off), r57, r59, z6, z7 (struct arguments), v34, w34, w44,
  and gen2 seed 962 program 192. w1, w2 and w3 are BUG-377. I did not look for the causes of the others.

## What was run

- By hand: about 400 small functions, each run with five arguments against clang on both compilers:
  every program of reviews 2 and 3, hidden names (nested, static, extern, enum, typedef, for), goto,
  switch and loop entries, do, comma, ?:, &&, chains, _Bool, signed bytes, words, longs, floats, division, calls, inlined
  functions, macros, compound literals, VLAs, all in-place operators, i[a], *(a + i), a[i++]++, and 25
  forms of block externs. Apart from the two findings none is right on main and wrong here.
  Clang's 32-bit int gives another result for two of them; there the branch has the 16-bit value.
- 163 hand cases of the earlier reviews (125 files): none right on main and wrong here. 216 crossings of chained assignments: 209
  right on both, 7 without a comparison program.
- New generator gen7.py (decrements of typed members, hidden names, labels, loops, chains, `while (r--)`):
  seeds 701 to 704, 250 programs each, all run against clang; seed 705, 60 programs, with dccpeep. None right on main and
  wrong here. Of the 1060 programs 311 did not build or run on the host or on either compiler, mostly because of a
  declaration directly after a case label, so about 750 programs were really compared (most invalid ones in 701 and 702; the
  generator is corrected). Seventeen differed from clang on both compilers: 16 use uint16_t arithmetic, which depends on
  the size of int, and are right with int32_t; one reads a local whose initializer a case label skips.
- Older generators, 200 programs each: gen6 621, gen3 961, gen2 962, gen 963, gen5 603. The 470 programs with
  other code were run against clang: 376 right on both, 85 repaired, 9 on neither (8 of them gave no
  result on the host), none worse.
- Options -g and -c -fstack-check: only checked that the programs compile.

Not tested: the test suite, prepush, other hosts, a sanitizer build, separate modules at run time.

Generator, scripts and programs: /home/dave/dcc-wt/scratch-rv-s6nar/s (h1.txt and h8.txt hold the findings; run
`python3 multi.py h1.txt [-p]`).
