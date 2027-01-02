BLOCKING

Second review of landing 7, "Keep the types of functions in the type table", `~/dcc-wt/stk` 38add997 (HEAD~1).
The binary used is that of HEAD, ec179e8b, built 18:03:15, so it includes the address-cache commit and the refusal of `l(5)`.
Compared with `~/dcc-wt/par` (main b7c28776) and `~/dcc-wt/l6` (the previous parent); HEAD~2 itself is not built anywhere.
Every result below is from the current binary.

B1-B4 of the first report are fixed as written there. Three regressions remain: two are programs that main compiles
correctly and stk refuses, one is slower code. No program was found that gives a wrong result in stk and was right or
refused in main.

## R1. Rest of B1: a variable bound after a constant one is refused

```c
#include <stdio.h>
int m[2][2][3] = { { { 1, 2, 3 }, { 4, 5, 6 } } };
int (*row(void))[2][3] { return m; }
int f(int n, int (*(*p)(void))[2][n]) { int *q = (int *)(*p)(); return q[5]; }
int main(void) { printf("%d\n", f(3, row)); return 0; }
```

- clang 6; par and l6: 6 (peep and nopeep).
- stk: `error DCC-E0401: constant integer expression expected near 'n'`.
- Same for an enum constant first, `[EN][n]`. `[n]`, `[n][2]` and `[n][n]` are right. Three dimensions and a local
  `[2][n]` are refused by par too (only the message differs).
- Cause: `src/dcc/dcc_expr.c:41` `next_array_dim_is_variable` looks at the first `[` only; `parse_pointer_array_suffixes`
  (called after the test at :278) then meets `n`. It should look at every dimension of the suffix.

## R2. `(*&**y)(n)` of an array of function pointers is refused

Missed in the first review; l7 has it too.

```c
#include <stdio.h>
typedef int (*F)(int);
static int dbl(int a) { return a * 2; }
F y[2] = { dbl, dbl };
int main(void) { printf("%d\n", (*&**y)(2)); return 0; }
```

- clang, par and l6: 4. stk and l7: `error DCC-E1002: unsupported expression statement`.
- Same for a local array and for `(*&***w)(n)` with `F *w[2]`. A pointer `F *z`, a member array, `y[1]` and `(y + 1)`
  are right.
- Cause: the folds of `*f` and `&*f` in `src/dcc/dcc_ast_build.c` (~1609-1617) turn the callee into `**y`, and the call
  puts one `*` back (~1470). `(**y)(n)` with an array `y` is refused in both trees, an old fault that this spelling
  avoided before. Accepting `(**y)(n)` would fix both. The spelling is rare, so this is blocking by the letter.

## R3. Rest of B2: `inline_local_reaches` refuses bodies that the parent expanded correctly

`outer` is carried into operands whose value is not the one dereferenced. Peep on, whole program with 4 calls of `f`,
Z80 cycles; `tb` is an int array, `pa` and `pb` int pointers, `y` an array of F. Results are right in both trees.

| body of `static inline int16_t f(F f)` | par | stk |
|---|---|---|
| `F l = f; return tb[!l];` | 11409 | 12551 |
| `F l = f; return tb[l ? 1 : 2];` | 11437 | 12271 |
| `F l = f; return tb[l && l != inc];` | 11581 | 12431 |
| `F l = f; return tb[l OR cnt];` (logical or) | 11442 | 12271 |
| `F l = f; return *(l ? pa : pb);` | 11329 | 12163 |
| `F l = f; return *(l, pa);` | 11157 | 11859 |
| `F l = f; return ap(y[!l], 3);` | 11474 | 12144 |
| `F l = f; return ap(&*l, 3);` | 11232 | 12120 |
| `F l = f; return *(F *)&l == x;` | 9107 | 9619 |
| `F l = f; return sizeof((*l)(3));` (also `sizeof(l(3))`) | 8221 | 9267 |
| `F *l = f; return tb[!l[1]];` (parameter `F *f`) | 11409 | 12655 |
| `F *l = f; return tb[l[0] ? 1 : 2];` (parameter `F *f`) | 11437 | 12311 |
| `F *l = f; return *(*l && l[1] ? pa : pb);` (parameter `F *f`) | 11798 | 12383 |

- Cause: `src/dcc/dcc_func.c:432`. Only AST_CALL and binary operators other than `+` and `-` reset `outer`.
- Suggestion (not tried): reset it also for `!`, `~`, `&&`, logical or, the condition of `?:` and the left operand of a
  comma; take one off for `&`; do not enter a `sizeof` operand. Keep it for the arms of `?:`, the right operand of a
  comma, casts and `=`.
- `*l != 0`, `!*l`, `*l ? 5 : 6`, `if (*l)` and `*l == *x` are also slower, but I take the old expansion to have read code
  bytes and been right only by luck (not checked in its assembly). Refusing them looks correct.

## The points you asked about

- Reproducers: B1 (three forms), B3 (also plain `r2(mk, 3)` and `r2(mk, 3).y`) and B4 are right, peep and nopeep.
- B2 table: all seven rows are right, and neither cycles nor MAC lines are above par or l6.
- `inline_local_reaches` misses nothing I could find. 283 programs, peep and nopeep: assignments, `?:`, casts, comma,
  nested calls, `if` bodies, void bodies, direct calls, `F *q = &f`, `F **q = &f`, struct, long and `const char *`
  signatures. 377 valid random programs of 3 inline functions each, peep only. None gives a wrong result in stk; of the
  random ones 1 is newly refused (R2) and 2 are refused in all trees.
- Shared argument rule: 147 programs (49 arguments: struct values, rows, pointers, nested calls, members, compound
  literals, function names; each to K&R, prototyped and variadic callees that return a struct and an int), peep only:
  none worse, slower or longer than par or l6.
- `dims[0]`: 198 programs (33 declarations: strings, nested, designators, structs, unions, typedef'd `T[]`, function
  pointers; each static, extern, tentative and block-scope), peep only: none worse, slower or longer.
  `int16_t (*a[])[3]` is refused in all trees.
- Code of 1222 files in `tests/` is the same as par and l6 in normal, `-g` and `-gline` mode, apart from files that one
  of those trees refuses and `tstdc.c`, which prints `__TIME__`.
- No compiler crash or hang. An inline body with up to 4000 uses of the local compiles in the same time as in par.
- The `w-bug*` folders are gone.

## Same in all trees (not blocking)

- `(**y)(n)` with an array `y`, and `(***w)(n)` with `F *w[2]`: refused.
- `int16_t (*(*p)(int16_t))[n]` as a local that is then assigned: refused.
