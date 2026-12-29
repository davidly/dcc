VERDICT: BLOCKING

Fourth review of `s6-types`, 14891ceb against 7b7d199e. The removal of BUG-317 is clean. Three regressions are in the
commits that stay (BUG-322, BUG-316, sizeof), and one case where the parent gave an error and the branch prints a wrong
value. The code of all of them was already in 0248ebd2; the second review missed them. All results hold without and
with the peephole on both compilers, unless noted.

## Blocking

1. BUG-322 (4b531e43): `(&*a)[i]` of an array of `void *` is rejected. The parent is right.
      #include <stdio.h>
      int main(void)
      {
          int x = 7, y = 8;
          void *a[2] = { &x, &y };

          printf("%d\n", *(int *)(&*a)[1]);
          return 0;
      }
   expected 8, branch DCC-E1002, parent 8. The same for local, static, file-scope and variable-length arrays, and for
   `*&(&*a)[1]`.
   The same commit rejects calls of functions whose result is `void *`:
      #include <stdio.h>
      int x = 7;
      void *get(int a) { return &x; }
      int main(void) { printf("%d\n", *(int *)(&*&get)(1)); return 0; }
   expected 7, branch DCC-E1002, parent 7. Also `(0, &*get)(1)`, `(&*&*f)(1)`, and `const void *` results. `(&*f)(1)`,
   `(&*get)(1)` and `(*f)(1)` are right.
   `**r++` and `**++r` of `void *(*r)[2]` are now rejected too. The parent compiled them, but the value was wrong in the
   small programs I made, so I do not count them.

2. BUG-316 (840f5d1e): `&**m` of a two-dimensional variable-length array of pointers gives a wrong address, with no message.
      #include <stdio.h>
      static void put(char **p) { p[0] = "ab"; p[1] = "cd"; }
      static void go(int n)
      {
          char *m[n][2];

          put(&**m);
          printf("%s %s\n", m[0][0], m[0][1]);
      }
      int main(void) { go(2); return 0; }
   expected "ab cd", parent "ab cd", branch prints garbage: the store goes to a wrong address. Seen with `int *`, `char *`
   and struct pointers. `&**m == *m` is 0 (parent 1), and `int **q = &**m; *q[1]` is wrong.
   Not proved, only read: `mir_declared_is_pointer_array` now answers no for every variable-length array, also for one
   whose `*` is a row and not a pointer.

3. BUG-322 with the same arrays: `**m` of `void *m[n][2]` was an error and is now a wrong value.
      #include <stdio.h>
      int x = 7;
      static void go(int n)
      {
          void *m[n][2];

          m[0][0] = &x;
          printf("%d\n", *(int *)**m);
      }
      int main(void) { go(2); return 0; }
   expected 7, branch 3177, parent DCC-E1002. `*(*m + 1)`, `**(m + 1)` and `&**m` are alike. For other pointers `**m` is
   wrong or rejected on both builds. BUG-332 names only the difference of rows and `*(v[1] + 2)`.

4. sizeof (0240f85c): an array whose bound is `sizeof` of an array that it hides, when that one hides a third of the same
   name. The storage still gets the size of the outermost one, but `sizeof` now gives the right, larger size. The array is
   then written past its end.
      #include <stdio.h>
      #include <string.h>
      int main(void)
      {
          char x[1];

          x[0] = 1;
          {
              char x[8];

              memset(x, 2, sizeof x);
              {
                  char x[sizeof x];

                  memset(x, 3, sizeof x);
                  printf("%d ", x[0]);
              }
              printf("%d %d %d\n", x[0], x[4], x[7]);
          }
          printf("%d\n", x[0]);
          return 0;
      }
   expected "3 2 2 2" and "1", branch "3 3 3 2" and "1", parent as expected. The parent is right by luck: its inner array
   has 1 byte and its `sizeof` says 1 too, so the two agree. DCC_BIND_AUDIT=1 reports it on both builds ("arrlen bound=8
   live=1"). It is a rare form, but by the rule a program that printed the right text now prints a wrong one.
   Not recorded. With only two levels in nested blocks (`{ char x[4]; { char x[sizeof x * 2]; } }`) both builds reject
   the program (DCC-E0201), also not recorded.

## Non-blocking
5. BUG-333 says that a call through `&**f` is rejected. For a `void *` result the branch compiles it and calls a wrong
   address (`(&**f)(1)`; the parent rejects it). I count it under BUG-329 (a callee with `*g` as a value inside).
6. BUG-317 names only arrays. A plain pointer is wrong too, on both builds:
   `typedef int (*F)(int); F t[2] = { d, d }, *q = t; (*q)(5)` as locals: expected 10, both print nothing. BUG-323 names this
   only for pointer results.
7. Older, not recorded, the same on both builds: with `struct P *(*r)[2]`, `(*r)[1] - g` gives 2 for 1 and `*r[1] - g` 4 for 2
   (not divided by the struct size).
The other recorded texts are true as far as I tested: all 34 reproducers fail as the runner expects, and `(**f)(5)`, a
`float` argument in BUG-330 and a variable-length array through a typedef in BUG-325 behave as written.

## The removal
`git diff 0248ebd2 14891ceb -- src` takes out ast_stepped_operand, ast_callee_root, ast_loads_to_function and
ast_call_callee_value, and brings back the parent's loops, mir_call_callee_base and the test of `s->is_array`. Nothing
left refers to the removed code. 4,378 callee programs (1,500 of gfn4.py and 800 of ga.py with new seeds, 1,358 of g1.py,
720 of g3.py) were compiled by both compilers and the .mac files compared: 4,342 are the same or rejected by both, 36 differ.
All 36 are in gfn4.py and have a `void *`, `int16_t *` or struct pointer result and a `*` or `&*` in the callee:
- 10 right on the parent, rejected now: finding 1.
- 15 wrong or rejected on the parent, right now (BUG-321, BUG-322, `(*ra)[one]`).
- 7 differ in code only and are right on both.
- 4 wrong on the branch and wrong or rejected on the parent (BUG-317, BUG-329).
1,136 more programs of written spellings (71 forms, 8 result types, local and global): 16 right on the parent and rejected
now, all finding 1; 84 rejected by the parent, of which 14 are right now and 70 wrong (`*f` as a value, BUG-329).

## What else was checked
About 16,000 programs in all, callees included. About 4,500 were run, most against clang; the others were only
compared as .mac files, and an equal .mac proves no regression, not a right result.
- Data pointers: 5,107 random programs over 91 lvalues and 56 uses (store, `+=`, `++`, compare, conditional, argument, loops,
  switch, copies; 10 element types; global, local, static, parameter, VLA, `const`, `volatile`). 1,300 of them run, 2,722 more of
  `void *` compared. 973 written forms run.
- `&*a`: 2,275 programs with branches, loops, `goto`, reassignment, members, rows and VLAs. 188 that the parent gets wrong are
  right now. The failures are findings 1 and 2 and `++*pq` of a `void ***` (BUG-323).
- sizeof: 1,200 random programs of nested scopes, tags, typedefs, enums, VLAs, for-init, inlined functions, and 70 written ones,
  branch against parent. 4 random ones differ; the three I worked through are right now. Finding 4 came from the written ones.
- Far VLAs: 700 programs, 81 differ; of the 51 of these that were run, none was right on the parent and wrong now. 400 with the stack check: 26 differ and
  the branch equals clang in all 26 (compared by eye).
- Look-ahead (BUG-319, BUG-320): 300 programs, 65 rejected by the parent; 60 of them right now, 5 not valid for clang.
- Time: scripts/check-compile-scaling.py on both and seven shapes at 100 to 800: no new quadratic growth. Other checks were running
  on this machine, so single times are rough.
- The four new tests of the branch pass and fail on the parent.
Not covered: the test suite, perf_baselines, -g, module builds. dgbee was not used.
The branch moved on to d63e0d7d while I worked; this verdict is for 14891ceb.

Programs: /home/dave/dcc-wt/cr4-scratch (m2, m4, m5, m6, m7 minimal programs; gd.py, gs.py, gm1.py, gm3.py, gz.py, gw.py generators).
