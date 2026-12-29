NON-BLOCKING - c098eeb2 (parent for comparison: main 17b23f56)

No valid program was found that is right on main and wrong, rejected or
crashing on the branch. All results are from my own builds of the two commits.

## The points asked for

- Finding 1 of review 1: repaired. q1.c, q2.c and q3.c give the same code as
  main.
- Review 2 (bl.c, bl2.c) and review 3 (cc.c, both programs): right, the same as
  main, with and without the peephole pass.
- BUG-378 (sh1b.c, sh5b.c): right on the branch, wrong on main.
- DCC_BIND_AUDIT=1: no audit message from the branch in any program. Main
  stops with "type bound=33 live=2" in many generated ones.
- No case needed the accepted exception (two BUG-375 errors that cancel out).

## Findings (both non-blocking)

1. "function has more locals than its frame scan counted" remains when the
   block extern is declared directly in the body, in the same block as the
   register int. Main stops in the same way (ex2.c):

       int f(void) { register int r; extern int late; r = late; return r; }
       int late = 700;
       int main(void) { return f() != 700; }

   With the extern in an inner block (ex1.c, ex3.c, ex4.c) the branch compiles
   and is right, and main stops.

2. Compile time of functions with very many narrowing candidates is higher by
   a constant factor. The growth per doubling is the same as on main (about 4
   to 5.5 times on both), so it is not a class worse. User CPU seconds, best
   of 9 runs (4 runs for n=400), branch / main:

       n plain ints            100: 0.097/0.087  200: 0.462/0.404  400: 2.286/2.039
       n register ints         100: 0.138/0.112  200: 0.683/0.534  400: 3.776/2.922
       n registers from an int 100: 0.116/0.101  200: 0.490/0.422  400: 2.285/1.986

   That is 11 to 14, 23 to 29 and 14 to 16 percent. Other shapes (arrays,
   blocks, enumerators, long bodies, many functions) were close to main in one
   noisier wall-clock run; block externs were 11 to 19 percent slower there.

## What was run

- tests/*.c: 943 programs, 940 with the same code. tcstbyte 122 (main 118),
  tnarenum 147 (141) and tnarinit 217 (205) are larger; main is wrong in all
  three. These were compared as code; the test suite itself was not run.
- 680 narrowing forms: 632 same code, 48 differ, all 48 wrong on main and
  right on the branch.
- Hand tables: 238 right on both, 28 repaired, 91 not right on either.
- 216 chained-assignment crossings: 188 right on both, 21 repaired, 7 where the
  comparison program did not build on the host (no result).
- Generators, new seeds, 300 programs each, against clang. For all but gen5
  only the programs whose code differs were run:

      gen5 511       239 right on both,  61 repaired
      gen3 951       266 same code; 23 right on both,  4 repaired,  7 neither
      gen2 952        92 same code; 97 right on both, 73 repaired, 38 neither
      gen  953       100 same code; 110 right on both, 68 repaired, 22 neither
      gen6 611-613   112 right on both, 263 repaired, none wrong on the branch

  "Repaired" includes programs that main refuses to compile. gen6 is new:
  block externs defined later, enumerators and hidden names.
- "Neither" (hand tables, gen, gen2, gen3) includes programs clang rejects. The
  100 that clang accepts were compared value by value: 94 print the same on
  both compilers, 6 differ, and none has a value that is right on main and
  wrong on the branch. I did not trace each one to BUG-375, 376 or 377.
- gen6 611-613, compile only: 574 compile on both, 143 only on the branch, 183
  on neither, none only on main. Seeds 601-603 (900 programs): none only on
  main. These three seeds could read uninitialised variables, so only their
  compile result counts.

## Not tested

The test suite, prepush.py, -g output, separate modules, other hosts, a
sanitizer build of the compiler. With the peephole pass on, only the 11 named
programs were run. The exact cost behind finding 2 was not profiled.
