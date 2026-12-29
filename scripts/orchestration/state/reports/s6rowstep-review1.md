BLOCKING

Branch s6-rules 15d55541 against parent a998decc and clang. All results are the same with peep and nopeep.

## 1. BLOCKING, new wrong code: `*p[0]` of a parameter that is an array of row pointers
Program m/f2.c. Applies to `T (*p[N])[M]`, `T (*p[])[M]`, `row *p[]`, `row **p`.
```c
#include <stdint.h>
#include <stdio.h>
int16_t a[4][3] = {{1,2,3},{4,5,6}};
static int16_t get(int16_t *r) { return r[1]; }
int16_t first(int16_t (*p[])[3]) { int16_t *r = *p[0]; return r[1]; }
int16_t second(int16_t (*p[])[3]) { return get(*p[0]); }
int16_t third(int16_t (*p[])[3]) { return get(p[0][0]); }
int main(void){ int16_t (*q[2])[3]; q[0] = a; q[1] = a + 1;
 printf("%d\n", first(q)); printf("%d\n", second(q)); printf("%d\n", third(q)); return 0; }
```
clang 2 2 2; parent 2 2 2; branch 0 0 0. No error.
A store through the pointer goes to a wild address:
`void f(int16_t (*p[])[3]){int16_t *r=*p[0];r[1]=77;}` leaves a[2][1] at 21 (clang and parent: 77).
With an index other than 0 the parent was wrong too (row stride on p). Index 0 / `*p` was right there.
An array object (`int16_t (*t[2])[3]; g(*t[0])`) has the same fault in both compilers, so parameters now join it.

## 2. BLOCKING, valid programs rejected: element access through `p[0]` or `*p`
Program m/f3.c.
```c
#include <stdint.h>
#include <stdio.h>
int16_t a[4][3] = {{1,2,3},{4,5,6}};
int16_t first(int16_t (*p[])[3], int i) { return p[0][0][i] + (*p)[0][1] + (**p)[2] + ***p; }
int main(void){ int16_t (*q[2])[3]; q[0] = a; q[1] = a + 1; printf("%d\n", first(q, 1)); return 0; }
```
clang and parent agree (SAME); branch: `error DCC-E1002: unsupported return expression`.
Also `(*p[0])[i]`, `*(*p[0]+1)`, `*(p[0][0]+i)`, `**p[0]`, `*p[0]==a[2]`, stores and `+=` to them, and
`r = p[0][0];` (E0920). The accepted list covers only forms the parent compiled wrong; these it compiled right.

## 3. BLOCKING, valid program rejected: 32-bit step of a member `row **pp`
Program m/f1.c.
```c
#include <stdint.h>
#include <stdio.h>
typedef int16_t row[3];
struct S { row **pp; } s;
int16_t a[4][3];
int16_t (*q[4])[3];
int main(void){ int32_t k = 2; s.pp = q; s.pp += k; printf("%d\n", s.pp == q + 2); return 0; }
```
clang 1; parent 1; branch: `unsupported 32-bit step of a pointer to an array; step a local copy of the pointer`.
Also a member `row **pp[2]` with `s.pp[i] += k`. pp points to a pointer, not to a row, so the 2-byte step is right.
The advice cannot be followed: a local `row **l` is itself rejected by dcc.
Cause: dcc_types.c sets field.row_size_lost for any `type_ptr_depth(ftype) > td_base_depth`; it should be
exactly td_base_depth + 1.

## 4. BLOCKING by the "parent rejects, now compiles wrongly" rule: `(row *)p[i] + 1`
Program m/f4.c.
```c
#include <stdint.h>
#include <stdio.h>
typedef int16_t row[3];
int16_t a[4][3];
int f(int16_t (*p[])[3], int i) { row *r = (row *)p[i] + 1; return r == a + 2; }
int main(void){ int16_t (*q[2])[3]; q[0] = a; q[1] = a + 1; printf("%d\n", f(q, 1)); return 0; }
```
clang 1; parent: `error DCC-E1002: unsupported initializer expression`; branch 0 (steps by an element, 14 instead of 18).
The same with `(int16_t (*)[3])p[i] + 1`. The underlying fault is old: `(row *)x + 1` for a plain local x is wrong in both (m/f5.c).

## 5. BLOCKING by the letter, degenerate: a row the size of one element
`static int16_t (*p)[1]; p += k;`, and a member, an array element or `typedef int16_t r1[1]; r1 *m` with one.
clang 4; parent 4 (right, the element is the row); branch: the 32-bit step error. (`a22`-`a26` in t1.py; also `struct T (*p)[1]`.)

## 6. NON-BLOCKING
- An unreachable step (`if (0) s.p += k;`) is now an error; the parent compiled it and the program ran right. Unavoidable for a compile-time rejection.
- 32-bit steps that still compile and step by an element (12 expected, 4 given), the same in the parent:
  a global or extern `row *n[3]; n[i] += k` (dcc_func.c sets the mark only from g_ptr_array_dim_count, not for
  pointer_over_array_typedef); a member `row **pp; *s.pp += k`; `*&p += k` and `(&p)[0] += k` of a plain global or local row pointer.

## Checked, no fault found
- Ordinary pointer steps next to row pointer declarations: members, nested/anonymous structs, unions, statics, globals, extern,
  block scope, for-init, several declarators, function pointer members with row parameters, typedefs, K&R, static inline.
- Unchanged against the parent: `T (*p)[M]`, `T p[][M]`, `row *p`, `row p[]`, `row p[][K]`, `T p[][n]`, function pointer arrays.
- Prototype then definition, K&R, char/long/struct/pointer/2-D rows of BUG-367: right through a local copy. The advice in the message is right for all but finding 3.
- 220 random programs (gen.py, seeds 770000-770219): no regression; 168 wrong in the parent are right in the branch, the few
  rejected ones are rejected by both.
- runall.py: SIGTERM/SIGINT/SIGHUP at 0.05-5 s, process group, double Ctrl-C, DCC_STRESS_SUPERVISE=1: exit 128+n, own folder gone,
  no process left, neighbouring files kept. --keep-build and failed runs keep their folder. Import changes no signal handler.
  Windows was only read, not run.
- check-compile-scaling.py: normal, failing, missing command and timer kill work; a timeout is now CalledProcessError, not TimeoutExpired.
- chk.sh: exit codes 0/1/2 as the parent's; endless output is limited for host and target. `unset DCC_RUNTIME`: read only.

Test programs: t1.py-t5.py, gen.py (harness h.py), m/, c/.
