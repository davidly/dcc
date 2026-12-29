VERDICT: NON-BLOCKING ONLY

Second review of `s6-types` 0248ebd2 against 7b7d199e. No program was found that the parent compiled
correctly and the branch does not. Results without and with the peephole are the same unless noted.

## The first review's findings
1, 2, 3, 6 and 10 are fixed: every listed form was run again and equals clang. 3 also holds for a struct body
and for nested probes. 4 is fixed: two diagnostic files, both report E0201 (the parent accepts both).

## Findings (all non-blocking)

1. Host time: a long callee chain of steps that are not literals. This is the one to weigh, as the rule makes new
   quadratic time blocking. The growth is quadratic in both builds, but the branch does about 18 times the work.
   `typedef int (*F)(int); int d(int); int one; int main(void) { F t[2] = { d, d }; return (*(t+one+one+...))(5); }`
   Calls of `ast_pointer_expr_type` (counted in an instrumented copy), by number of `+one`:
       terms        100      200        400        800         1600
       branch    91,725  363,425  1,446,825  5,773,625  23,067,225
       parent     5,773   21,523     83,023    326,023   1,292,023
   dcc time in s, 100 to 1600 terms: branch 0.023 0.057 0.183 0.467 2.083, parent 0.017 0.035 0.092 0.092 0.354.
   `(t+one+one+...)[0](5)` is alike. `+1` chains are not affected (equal counts).
   Cause (read from the code): `ast_stepped_operand` walks all of `n->a` at each step unless the right side is an
   integer literal, and `ast_callee_root` and `ast_loads_to_function` call it for each step of the chain.
   I call it non-blocking because the order of growth is the parent's own and 100 terms cost 6 ms.

2. BUG-317 is not fixed for every spelling: after a step or subscript, `&` of an object ends the search for the
   prototype. The right function is called, but a 32-bit or float result is wrong. The parent is wrong too.
   `#include <stdio.h>`
   `typedef long (*F)(int); long c(int a) { return a + 70000; }`
   `int main(void) { F t[2] = { c, c }; printf("%ld\n", (*(&t[1] - 1))(1)); return 0; }`
   clang 70001, branch a wrong number that differs with the peephole, parent prints nothing or a wrong number.
   Also `(&f)[0](1)`, `(*(&f + z))(1)`, `(&t[1])[z](1)`, `(*(&t[2])[-1])(1)`. With an int result they are right.

3. The text of BUG-329 says that `*g` of a function pointer is right in a call. That holds only for `(*g)(x)`.
   With a pointer result, these call a wrong address:
   `#include <stdio.h>`
   `char cc[] = "abcdefgh"; char *c(int a) { return cc + a; }`
   `int main(void) { char *(*f)(int) = c, *(*g)(int); puts((g = *f)(1)); return 0; }`
   clang "bcdefgh", branch prints nothing, parent rejects it (E1002).
   Also `*(0, *f)(1)` (parent rejects); `(0, *f)(1)`, `(k ? *f : c)(1)`, `(&**f)(1)`, `(*&**f)(1)` and `(0, *c)(1)`
   (parent wrong too). I count this under the recorded limit BUG-329, as `h = *g` is its own example; the text needs
   the correction. If it is not taken as recorded, `(g = *f)(1)` is a wrong result where the parent gave an error.

4. A cast to a pointer to a function pointer that is written without a typedef has its `*` dropped. Parent the same.
   `#include <stdio.h>`
   `int d(int a) { return a * 2; }`
   `int main(void) { int (*t[1])(int) = { d }; void *v = t; printf("%d\n", (*(int (**)(int))v)(5)); return 0; }`
   clang 10, branch and parent print nothing or a wrong number. With `(*(F *)v)(5)` it is right. Near BUG-325, which says such
   declarators are rejected; in a cast they are accepted.

5. Two older errors of two-dimensional VLAs, not recorded, the same on the parent:
   `#include <stdio.h>`
   `static void f(int n) { int v[n][4]; printf("%d\n", (int)(&v[2] - v)); }  int main(void) { f(5); return 0; }`
   clang 2, both builds 8 (elements, not rows).
   `static void f(int n) { int v[n][3]; v[1][2] = 77; printf("%d\n", *(v[1] + 2)); }  int main(void) { f(5); return 0; }`
   clang 77, both builds another number; `v[1][2]` is right.

6. `(*(z ? &t[0] : &t[1]))(1)` is rejected (E1002) for any result, `(*(*&t))(1)` and `(&**c)(1)` for an int or long
   result. The parent rejects them too.

Not a regression: `(0, fc)(5)` and `(*&fc)(5)` of a `__fastcall` function are now rejected. The parent accepted them
but passed the argument on the stack, where the callee does not look.

## What was checked
About 20,000 programs, each compared as clang, branch without and with the peephole, parent without. The branch ran with
DCC_BIND_AUDIT=1 without the peephole; no audit message. None was right on the parent and wrong on the branch.
- Callees (E): 7,140 programs of random signature (13 result types, up to 3 arguments of 17 types, variadic) times 44
  spellings, as local, global, loop and inlined parameters. About 2,300 were wrong or rejected on the parent and are
  right now. The failures left are findings 2 and 3, BUG-323, BUG-329 and undefined order in my generator.
  Also 500 from the first review's typed grammar with a new seed, 141 fixed forms, `++`/`--`, getters, casts.
- Far VLAs (F): 5,100 programs with 0 to 400 bytes of other locals (many near 128), 1 to 4 VLAs of 8 types,
  copies, struct stores, loops and nested VLAs. In the main batch of 4,000 the branch repairs 261. Each of its 156
  failures, the same on both builds, contains a form of finding 5; I checked this by pattern, not one by one.
- Look-ahead in a bound span (B): 6,400 programs with narrowed arrays and registers before inner blocks with enums,
  structs, unions, typedefs, statics and functions declared more than once. 1,362 were rejected by the parent and are
  right now. No failure.
- Scopes and sizeof (A): 200 programs, new seed; five differ, the same on both builds. I took them for BUG-298 from
  their pattern and did not reduce them. Data pointers (C, D): 400, new seed; two differ, the same on both builds, not
  reduced. About 125 programs by hand over all parts.
- The seven new tests of the branch pass; five of them fail on the parent, as claimed.
- Time: 34 shapes at 100 to 800 and more (callee chains, sizeof, nested and sibling blocks, VLAs) and
  scripts/check-compile-scaling.py: only finding 1 differs in growth or work. Several shapes stop at a nesting limit
  near 200, in both builds.
Not covered: the test suite, perf_baselines, -g, -fstack-check, module builds, the parent with the peephole.

Generators and programs: /home/dave/dcc-wt/cr2-scratch (ga.py callees, gv.py VLAs, gp.py look-ahead, g8.py forms,
perf.py and cntrun.py time).
