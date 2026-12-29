BLOCKING

Branch s6-rules2 2fbfc156 against parent a998decc and clang. PRE = the declarations of h.py (`row` is int16_t[3], K = 2 is int32_t).
Every blocking finding is a valid 32-bit step that the parent compiles right and the branch rejects with
"unsupported 32-bit step of a pointer to an array; step a local copy of the pointer". No new wrong code was found.

## 1. BLOCKING: an ordinary pointer member after a function pointer member with a `row` parameter, same declaration
```c
#include <stdint.h>
#include <stdio.h>
typedef int16_t row[3];
struct Port { int16_t (*read)(row *), *next; } port;
int16_t a[9]; int32_t k = 2;
int main(void) { port.next = a; port.next += k; printf("%d\n", (int)(port.next - a)); return 0; }
```
clang 2, parent 2, branch: the error. (t9.py min1; t7.py n17, n25, n29.) Also in unions and anonymous structs, with a parameter
`row` or `grid *`, and for every later `*p` of that declaration. `*next, (*read)(row *)` and separate declarations are fine.
Cause: the parameter list overwrites g_typedef_array_* / g_typedef_base_type, which row_pointer_level() then reads for the next
declarator. parse_struct_definition() already saves td_dim_count, td_base_depth and td_dims before the list: use those.
Static and local declarations are right. At file scope the parent has the same leak as wrong code (see 5).

## 2. BLOCKING: a parameter `row *p[][2]`
```c
row *z[3][2];
int16_t f(row *p[][2], int32_t k) { row *r; p += k; r = p[0][1]; return r[1][2]; }
/* z[2][1] = a + 1; f(z, 2) */
```
clang and parent agree, branch: the error (t10.py min3, t7.py n0, n1, n2, t4.py g27). With a 16-bit k it compiles and is right.
p steps by two pointers, and that stride is kept. The type is two levels above the row, so row_size_lost is 2, and
`symbol->dim_count > 0 && depth == 0 && row_size_lost > 1` takes the dimension [2] for the row.

## 3. BLOCKING: an array of ordinary pointers whose bound names a pointer to an array
```c
int16_t *v[sizeof(int16_t (*)[3])];      /* v[1] = flat; v[i] += k; */
```
clang and parent agree, branch: the error (t9.py min4, t6.py k28-k31, k33, k34, t7.py n54-n64). Global, extern, static, local and
block extern; not as a member, where the level is read before the bound. Also `sizeof(*(int16_t (*)[3])0)`.
`sizeof(row)`, `sizeof(row *)` and a struct in the bound are fine. Cause: the type name in the bound leaves g_ptr_array_* set.

## 4. BLOCKING by the letter, degenerate: `*&p += k` and `(&p)[0] += k` with rows of one element
`int16_t (*p)[1];` as a global, local or parameter: clang and parent agree, branch: the error (t9.py min5, k105, k106, k119, k120,
k125, k126). `p += k` is fine. The dim_count branch of ast_lvalue_lost_row_size() does not leave out one-element rows.

## 5. NON-BLOCKING: the same as in the parent
- 32-bit steps that still compile and step by an element (12 expected, 4 given):
  `typedef int16_t (*rp)[3];` and any object of type rp (global, local, static, member, array element);
  `p[0][1] += k` of a parameter `row *p[][2]`; `**s.r` and `s.r[0][i]` of a member `row ***r`; `p += k` and `*&p += k` of `T p[][n]`.
- A global `row *(*p)[2]`: `p += k` and then `(*p)[1]` gives a wrong value.
- `int16_t (*f)(row *), *p;` at file scope: p takes the row's geometry, `p += k` moves 12 bytes instead of 4. Old wrong code with the
  cause of finding 1; not in what I saw of compiler-bugs.md. When f returns `int16_t *` the branch now rejects the step.
- A parameter `int16_t (*op[])(int16_t (*)[3])`: `op += k` moves 6 pointers instead of 2 in the parent; the branch rejects it. Good, but
  the message speaks of a pointer to an array. With `(row *)` as the parameter it is right in both.
- `if (0) s.p += k;` is still an error (accepted as unavoidable in the first review).

## Checked
- Findings 1, 2 and 4 of the first review are gone, and 3 (`s.pp += k`, `s.pq[i] += k`) compiles right. One-element rows compile except for finding 4 above.
- .MAC output of all 1197 .c files under tests/: identical apart from the version line. The only other difference is the new
  diagnostic. Of 1031 programs of mine, none has a different .MAC file; the branch rejects 236 more, all with the new message.
- Right: `*s.pp += k`, `*&p += k`, `(&p)[0] += k`, global/extern/static `row *n[3]`, `row **p` and `T (*p[])[3]` parameters with `p += k`
  are errors; nested struct definitions, multi-dimensional typedefs, block extern, extern then definition, K&R.
- Random: 200 programs with new seeds (gen2.py 880000-880149, gen.py 990000-990049): no regression. 58 of the first 150 used a local
  `row *v[3]`, which dcc rejects, so I ran those seeds again without it (gen3.py): no regression. Peep and nopeep agree everywhere.
- Not reviewed: scripts/, as asked.
