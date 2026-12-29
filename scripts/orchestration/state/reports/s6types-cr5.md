BLOCKING

Fifth review of `s6-types`. Reviewed commit: aa0dd887 ("Give a row of function pointers the prototype of their type
(BUG-330)"), compared with 7b7d199e. The subject moved twice during the review (f9073fb6, 01320e15, aa0dd887); every
finding below was repeated on aa0dd887, without the peephole. Findings 1, 2, 5 and 7 to 10 were also run with it, with
the same verdict. All programs are complete files in ~/dcc-wt/cr5-scratch/F (name in brackets).

Findings 1 to 6 are programs that the parent compiles correctly and the branch does not. Findings 7 to 10 were
rejected by the parent and now give a wrong value with no message.

## Right on the parent, wrong or rejected now

1. sizeof: silent overwrite of a neighbour variable [f1.c]
      #include <stdio.h>
      #include <string.h>
      char z[3];
      int main(void)
      {
          enum { k = 1 };
          if (k) {
              enum { z = sizeof z + 1 };
              char y[2], x[z];
              memset(y, 1, sizeof y);
              memset(x, 4, sizeof x);
              printf("%d %d\n", y[0], y[1]);
          }
          return 0;
      }
   clang "1 1", parent "1 1", branch "4 1". Same in a plain nested block and when z is a local array.
   x has 3 bytes of storage on both builds. `sizeof x` is 3 on the parent and 4 (the right value) on the branch, so
   the memset now passes the end. DCC_BIND_AUDIT=1 reports it on both builds: "arrlen bound=4 live=3".
   Cause (inferred from that message): the enumerator is evaluated again when the declaration is replayed, and there it
   finds itself (an int, 2 + 1 = 3) and not the array it hides. That is an older bug, not recorded in compiler-bugs.md.
   The parent was right only because both of its numbers were wrong in the same way.
   Nine random programs of 5,000 failed at run time or in the build through an enumerator that measures the name it
   hides. With such enumerators taken out, 15,000 more gave no regression.

2. sizeof / BUG-334: internal error [f3.c]
      #include <stdio.h>
      int y = 6;
      int main(void)
      {
          static char y[1] = { 1 };
          do {
              char y[sizeof y];
              for (int i = 0; i < 1; ++i) {
                  enum { y = (int)(sizeof y) };
                  { char a[y + 1]; a[0] = 7; printf("%d %d\n", y, a[0]); }
              }
          } while (0);
          return 0;
      }
   clang and parent "1 7", branch "fatal: internal: function has more locals than its frame scan counted".
   Same root as finding 1: the scan counts with 1, the replay with 2. The parent has the same fatal error for
   neighbouring programs (`char y[3]; int main(void) { for (char y[1] = { 1 }, *p = y; p; p = 0) { enum { y = (int)(sizeof y) }; { char a[y + 1]; ... } } }`).

3. BUG-322: the result of `(&*get)(1)` as a condition is rejected when it is `void *` [h1.c]
      #include <stdio.h>
      int x = 7;
      void *get(int a) { return &x; }
      int main(void)
      {
          if ((&*get)(1)) printf("yes\n");
          return 0;
      }
   clang and parent "yes", branch DCC-E1002. Also in `while` and before `?:`, for `(&*f)(1)`, `(&*M.f)(1)` and
   `const void *`. `!(&*get)(1)`, `(&*get)(1) != 0` and `get(1)` are right. For an `int *` result the parent rejects it
   too, so the branch now treats `void *` like the others. Already in f9073fb6.

4. BUG-322 / BUG-330: `(&*(0, f))(1)` with a `void *` result is rejected [g1.c, g1e.c]
      #include <stdio.h>
      int x = 7;
      void *get(int a) { return &x; }
      int main(void)
      {
          void *(*f)(int) = get;
          printf("%d\n", *(int *)(&*(0, f))(1));
          return 0;
      }
   clang and parent 7, branch DCC-E1002. This one is new in aa0dd887: 01320e15 compiles it. The narrowed loop in
   ast_callable_expr_prototype removes `&*`, and then stops at the comma behind it, because it only passes a comma that
   leads to another `&`. `(&*(f = get))(1)` fails in the same way, already in f9073fb6. 50 of 1,198 random callee
   programs are of finding 3 or 4.

5. BUG-334: the bound measures a variable-length array [f2.c]
      static void go(int n)
      {
          char x[5];
          x[0] = 1;
          {
              char x[n];
              memset(x, 2, n);
              { char x[sizeof x]; x[0] = 3; printf("%d ", x[0]); }
              printf("%d ", x[n - 1]);
          }
          printf("%d\n", x[0]);
      }
   go(9): clang and parent "3 2 1", branch DCC-E0001 "sizeof applied to a variable-length array is not supported".
   The parent took the size of the outermost x (5 for 9), so it is right by luck. The message is clear and names a real
   limit. By the rule it counts; I would accept it as a recorded limit.

6. BUG-332 (01320e15) and BUG-323: two rare forms
   a. [f5.c] with `void *m[n][2], *a[2], **q = a, *p;` and `void *id(void *p)`:
      `p = id(*(q + (m + 1 == &m[1])));` clang and parent 7, branch DCC-E1002. ast_is_void_vla_row follows both sides
      of every binary operator, so a comparison (or difference) of rows inside the offset makes `q + ...` a row.
      It should follow only + and -, and only the operand that is the pointer. Already in f9073fb6.
   b. [g2.c] with `void *a[2], **q = a, ***pq = &q;`: `sizeof *(*pq + 1) == sizeof(void *)` is 1 with clang and the
      parent, 0 on the branch. `sizeof **pq` and `sizeof (*pq)[1]` are wrong on both (BUG-323).

## Rejected by the parent, accepted now with a wrong value

7. BUG-322: `**` of a row pointer to `void *` that is a member, an array element, a cast or `c ? r : m` [f4.c, f4b.c]
      #include <stdio.h>
      int x = 7, y = 8;
      void *m[2][2] = { { &x, &y }, { &y, &x } };
      struct T { void *(*r)[2]; } s = { m };
      int main(void) { printf("%d ", *(int *)**s.r); return 0; }
   clang 7, branch 254, parent DCC-E1002. Also `**ar[1]`, `*(*sp->r + 1)`, `*sp->r[0]`, `**(one ? r : m)` with an array m,
   and `p = *(0, *r)`. In the 10,026 programs of the full product about 185 `void *` ones are of this kind.
   With `int *` elements `*(int *)**ar[1]` is wrong on both builds, which is not recorded.

8. BUG-330 / BUG-337: calls through a returned or stepped row have no prototype [f7.c, f8.c]
      #include <stdio.h>
      typedef long (*F)(long);
      long add(long a) { return a + 100000L; }
      long sub(long a) { return a - 100000L; }
      F t[2] = { add, sub };
      F (*get(void))[2] { return &t; }
      int main(void) { int two = 2; printf("%ld\n", (*get())[1](two)); return 0; }
   clang -99998, branch 200964450, parent DCC-E1002. Also `get()[0][1](two)`, `(**get())(two)` and, for a variable
   `F (*r)[2]`, `(r += 1)[0][1](two)`. Wrong for `long`, `float`, `char`, variadic and `int32_t *` signatures; right when
   the call needs no conversion (`int` argument and result). ast_callable_expr_prototype follows only `=`, not `+=`,
   and a function that returns a row has no funcptr_result_prototype (the second part is read, not proved).

9. BUG-332: a row of a variable-length array of `void *` [f6.c]
      static void go(int n)
      {
          void *m[n][2], *p;
          m[1][0] = &x; m[1][1] = &y;
          p = *(m[1] + 1);
          printf("%d\n", *(int *)p);
      }
   clang 8, branch 3250, parent DCC-E0920. Also `*(1 + m[1])` and `*(k[1][0] + 1)` of three dimensions. 01320e15 says that
   each spelling of this is rejected as before; these are not.

10. BUG-316: a store through a comma copies the struct [f9.c]
      struct P { int a, b; } s[3] = { { 1, 2 }, { 3, 4 }, { 5, 6 } };
      struct P *m[2][2] = { { s, s }, { s, s } };
      struct P *(*nx(void))[2] { return m; }
      int main(void)
      {
          *(0, *(nx() + 1)) = &s[2];
          printf("%d %d\n", m[1][0]->a, s[0].a);
          return 0;
      }
   clang "5 1", branch "-829 1", parent DCC-E1002. (That the struct is copied is a guess from BUG-316; the value is wrong.)

## Older, the same on both builds, not recorded as far as I saw
- An enumerator that measures the name it hides (root of findings 1 and 2).
- `(0, *r)[1]` of a row pointer steps by a row, for `int *`, `char *` and struct pointers: read, store and `&`.
- `T *w = *ar[1]; *w = p;`, `&(*sp->r)[1]` and `(e = *sp->r)[1]` write to or read from a wrong address.
- `(*(sp->r + 1))[1] += 1` with `int *` elements changes a wrong element. The difference `ar[1] - m` of row pointers is
  not divided by the row size.
- `static inline` function with `int z = 4; { int *p = &z; ... *p }` and a later `for (char z[6] ...) { char z[1]; }`:
  `*p` is wrong (m/rb4x.c).

## What was tested
About 80,000 generated programs were compiled by both builds and the .mac files compared; about 13,000 were run, nearly
all against clang with address and undefined checks. An equal .mac proves no regression, not a right result.
- Row pointers, random: 33,000 programs (20 element types and 60 row expressions: members, parameters, casts, calls,
  steps, conditions; 31 element spellings; 60 uses; global, static, local). 2,062 run.
- Row pointers, full product: 10,026 programs, 5,788 run. Of the 5,632 that only the branch accepts about 215 are wrong
  (finding 7, and the older `(0, *r)[1]`).
- Hidden names: 588 written combinations and 20,000 random nests (array, static, extern, typedef, enum, struct, VLA,
  for-init, switch, goto, do, parameter). 2,546 of the random ones run.
- Function pointers: 5,355 programs (11 signatures, 11 declaration forms), 1,828 differ, 1,501 run: no regression, 70
  wrong (finding 8, and BUG-317 for `(*t)` and `(*v)`). 1,198 random callees with pointer and long results: 50 regressions.
- Variable-length arrays: 4,500 programs of 1 to 3 dimensions, near and far frame slots, 270 run.
- The previous reviewer's generators with new seeds: 6,400 programs, 215 run. These gave findings 4 and 6b.
- BUG-338: 1,000 or so of the full product use a local array and the address of its rows; no regression.
- Options: 2,856 programs with no option, -g, -c, -fstack-check and -g -c: same acceptance on both builds under each. 315 run
  with the stack check. The runs were with and without the peephole, except the full product (without only). No audit
  message that the parent does not give.
- Time: 20 shapes (nested blocks with one name, long `+`, `,`, `&*`, `*&`, `?:`, nested subscripts and calls, many locals)
  and scripts/check-compile-scaling.py on both builds: no added superlinear growth. `*(*(m + 0 + 0 ...))` is superlinear on
  both (800 terms: 2.1 s, parent 1.8 s).
Not all runs were on aa0dd887: the row pointer, nested name and full product runs were on 01320e15. The full product and
10,000 of the nests were compiled again on aa0dd887 with the same counts; the two last batches of random rows were not.
Not covered: the test suite, perf_baselines, module linking, debugging.

Programs and generators: ~/dcc-wt/cr5-scratch (F minimal programs; gr.py, full.py, gsc.py, gsc3.py, gc.py generators).
