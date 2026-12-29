VERDICT: BLOCKING

Third review of `s6-types`, 5b5a0c6f against 7b7d199e, building on s6types-cr2.md (0248ebd2). One blocking finding,
new in 34d6da90. Everything below holds without and with the peephole unless noted.

## Blocking

1. A difference of two pointers on the left of the `+` is taken for the pointer of the sum.
   In `(e - b) + t` the callee's pointer is `t`, but `ast_stepped_pointer` answers `e`: for `-` it returns the pointer
   found in `n->a` and does not look whether `n->b` is a pointer too, in which case the node is an integer. 0248ebd2
   asked `ast_pointer_expr_type(n->a)`, which knows that. The call then takes the prototype and the geometry of `e`.

   a. Right on the parent and on 0248ebd2, wrong now (prints 0):
      #include <stdio.h>
      typedef int (*F)(int);
      int c(int a) { return a + 7; }
      struct S { int a, b; } s[2];
      int main(void) {
          F t[2] = { c, c };
          struct S *b = s, *e = s + 1;
          printf("%d\n", (e - b + t)[0](1));
          return 0;
      }
      expected 8, branch 0, parent 8 (parent also right with the peephole).

   b. Right on the parent and on 0248ebd2, rejected now, because the argument count of another function type is used:
      #include <stdio.h>
      typedef int (*F)(int);
      typedef int (*G)(int, int);
      int c(int a) { return a + 7; }
      int main(void) {
          F t[2] = { c, c };
          G g[2], *b = g, *e = g + 1;
          printf("%d\n", (e - b + t)[0](1));
          return 0;
      }
      expected 8, branch DCC-E1002, parent 8.

   c. A form of BUG-317 that 0248ebd2 repaired and that is wrong again:
      #include <stdio.h>
      typedef int (*F)(int);
      int c(int a) { return a + 7; }
      int main(void) {
          F t[2] = { c, c };
          char s[2], *b = s, *e = s + 1;
          printf("%d\n", (*(e - b + t))(1));
          return 0;
      }
      expected 8, 0248ebd2 8, branch prints nothing, parent prints nothing. With `long s[2], *b, *e` the branch rejects it
      (DCC-E1002; the parent compiles it, wrong). With a long function, `(e - b + t)[0](1)` prints 198578545 for 70001
      (the parent too; 0248ebd2 is right).

   Also wrong: `z + (e - b) + t`, `1 + (e - b) - 1 + t`, `&x[1] - x + t`, `e - b + get_table()`, and for a pointer result
   `q + 1 - q + t`. Right: `t + (e - b)`, `t[e - b]`, `(e - b)[t]`, `(e - b) * 1 + t`, `(int)(e - b) + t`.
   31 of my programs were right on the parent and are wrong or rejected now. All have this shape.
   The three tests above belong in tbug317.c; none of the present ones has a difference on the left.

## The second review's findings
- Finding 1 (host time) is fixed. Calls of `ast_pointer_expr_type`, counted in an instrumented copy:
      terms                200     400      800       1600
      t+i+i.. branch    21,725  83,425  326,825  1,293,625
      t+i+i.. parent    21,523  83,023  326,023  1,292,023
  Time is equal too (0.494 s and 0.503 s at 1600).
- Finding 2 is fixed: `(*(&t[1] - 1))`, `(&f)[0]`, `(*(&f + z))`, `(&t[1])[z]`, `(*(&t[2])[-1])` are right with int, long,
  float and pointer results, as globals and as locals.

## Non-blocking
2. `(z ? 0 : &f)[0](1)` finds no prototype: a long or float result is wrong (int is right). The same on the parent.
   `(z ? &f : &g)[0](1)` and `(z ? &t[0] : &t[1])[0](1)` are rejected, on the parent too. BUG-333 names only the `*` form.
3. `(~-2 + t)[0](1)` is rejected on both builds. Older, not reduced further.
4. Callees with nested `&*(... + i)` ask for types up to 16 times as often as the parent (176,665 against 11,183 at 80
   levels of `i + &*(`). Both grow by 4 for each doubling, and both compilers stop at a nesting limit below 100 levels;
   at 50 levels the time is 22 ms against 17 ms.

## What was checked
About 4,900 programs, compared as clang, branch without and with the peephole, and parent without; about 350 of them
(one signature whose result does not fit a 16-bit int) prove nothing and are not counted as evidence.
- 1,358 and 720 programs of written callee forms (about 170 spellings, 6 signatures, global and local): `&` of objects,
  elements, members, casts and calls; pointer on the right, nested parentheses, differences; arrays of 2 and 3
  dimensions and rows; getters, conditionals and null callees; `&` in neighbours and arguments.
- 864 programs of pointer differences: 9 types of the difference, 8 signatures, 12 spellings.
- 1,500 of ga.py and 500 of gfn4.py with new seeds: none right on the parent and wrong on the branch. The programs that
  the parent rejects and the branch gets wrong (28) are the same on 0248ebd2; I took them for BUG-323 and BUG-329, and
  a few for undefined order or enum overflow in the generator, from their form.
- 696 of the written forms were also run against 0248ebd2: 51 got worse, all of them finding 1.
- Growth at 200 to 1600 for 19 shapes (`t+i+i`, `i+(i+(i+t))`, `*&*&`, balanced sums, nested stars, subscripts, calls in
  calls), by time, 14 of them by count as well: no new quadratic growth. Nested shapes stop at the nesting limit on both.
- Recursion: both compilers refuse chains of more than 2,000 operators. Chains of 1,950 compile with the default 8 MiB
  host stack on both, and with 4 MiB on neither, so the new recursion does not change the limit at that step.
Not covered: the test suite, perf_baselines, scripts/check-compile-scaling.py, -g, module builds, the parent with the
peephole (except the minimal programs). For a short time two of my batches ran together, about 10 jobs instead of 5.

Generators and programs: /home/dave/dcc-wt/cr3-scratch (g1.py, g2.py, g3.py, perf.py, mn = minimal programs).
