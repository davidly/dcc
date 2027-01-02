BLOCKING

Adversarial review of `bind/func-types` HEAD b6a21741 (`~/dcc-wt/l7`) against its parent 5582c21a (`~/dcc-wt/l6`).
Four blocking faults. B1 and B2 are regressions of programs the parent compiled correctly; B3 and B4 are
programs the parent refused that now compile to a wrong result.

All programs assume:

```c
#include <stdint.h>
#include <stdio.h>
typedef int16_t (*F)(int16_t);
typedef int16_t Fn(int16_t);
static int16_t dbl(int16_t a) { return a * 2; }
static int16_t inc(int16_t a) { return a + 1; }
```

## B1. A pointer to a function returning a pointer to a VLA row is refused

```c
int16_t m[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
static int16_t (*row(int16_t i))[3] { return m + i; }
static int16_t f(int16_t n, int16_t (*(*p)(int16_t))[n])
{ int16_t *q = (int16_t *)(*p)(1); return q[2]; }
int main(void) { printf("%d\n", f(3, row)); return 0; }
```

- Expected 6. Parent: 6 (peep and nopeep).
- HEAD: `error DCC-E0401: constant integer expression expected near 'n'`.
- This program did not pass the sanitized host harness (HOSTFAIL; cause not established), so 6 is worked out
  by hand. Two smaller forms are checked against clang, right in the parent and refused now:
  the same parameter used only in `return p != 0 ? n : 0;`, and a local `int16_t (*(*p)(int16_t))[n]; (void)p;`.
- Using the row directly, `(*p(1))[2]`, was already refused by the parent.
- Cause: `src/dcc/dcc_expr.c:269`, the new `[` branch of `parse_funcptr_declarator` calls
  `parse_pointer_array_suffixes(return_type)`, which needs a constant bound.

## B2. Inline functions with a function-pointer local are no longer expanded: slower and bigger

```c
F x = dbl;
static inline int f(F f) { F l = f; return l != 0; }
int main(void) { int16_t i, t = 0; for (i = 0; i < 3; i++) t += f(x); printf("%d\n", t); return 0; }
```

Both trees print the right result, but the parent expanded the copy and HEAD emits a real function and calls it.
Whole-program figures, `-p` of ntvcm, peep on (the probes carry a few unused globals, equal in both trees):

| body of the inline function | cycles parent | cycles HEAD | MAC lines parent / HEAD |
|---|---|---|---|
| `F l = f; return l != 0;` | 5572 | 6160 | 100 / 116 |
| `F l = f; return l == g;` (g a parameter) | 5740 | 6415 | 103 / 122 |
| `F l = f; return ap(l, 3);` | 7783 | 8449 | 117 / 134 |
| `F l = f[1]; return ap(l, 3);` (F *f) | 7768 | 8296 | 119 / 138 |
| `F *l = f; return l == y;` (F *f) | 5719 | 6217 | 105 / 120 |
| `F *l = f; return l != 0;` (F *f) | 5554 | 6142 | 102 / 118 |
| `Cs l = r; return l == 0;` (Cs = `int16_t (*)(const char *)`) | 5803 | 6877 | 115 / 128 |

- Cause: `src/dcc/dcc_func.c:559`, `try_scan_inline_local_decl` now tests `!ct_is_kept(g_base_ctype)` instead of
  `!ct_has_row(g_base_ctype)`. `ct_is_kept` (`dcc_ctype.c:616`) is true for anything that reaches a function.
- Suggestion (not tried): give the scanned local its `ctype`, or refuse only bodies that call or dereference it.
- The test corpus has no such function, so the "code identical" comparison cannot show this.
- No change for a local spelled `int16_t (*l)(int16_t)`, `struct S *`, a row pointer, or a non-inline function.

## B3. The BUG-452 fix is missing for callees that return a struct (parent refused, now wrong)

```c
struct P { int16_t x, y; };
typedef struct P (*Mk)(int16_t);
static struct P mk(int16_t a) { struct P p; p.x = a; p.y = a * 3; return p; }
static struct P r2();
int main(void) { struct P p; p = r2(&*mk, 3); printf("%d\n", p.y);
                 p = r2(**mk, 3); printf("%d\n", p.y); return 0; }
static struct P r2(f, x) Mk f; int x; { return (*f)(x); }
```

- Expected `9 9`. Parent: refused, DCC-E1002. HEAD: compiles and prints nothing.
- Also: `typedef struct P MkF(int16_t); MkF *tab[2] = { mk, mk2 };` in a program that calls `r2(mk2, 1)`: the parent
  refuses the program, HEAD compiles it and loses that line.
- The plain `r2(mk, 3)`, `r2(*mk, 3)`, `r2((z, mk), 3)`, and a variadic `struct P r2(int, ...)` given `mk` are wrong
  in both trees, so the root fault is old; the commit widens what reaches it.
- Cause: `src/dcc/dcc_mir.c:2836` `mir_lower_aggregate_call_address_impl`, argument loop ~2884-2919. It pushes the
  function name as a struct. The adjustment with `ast_points_to_function` exists only in the sibling loop, line 5937.

## B4. Redeclaring an array of `Fn *` loses its bound (parent refused, now wrong)

```c
Fn *w[] = { dbl, inc };
extern Fn *w[];
int main(void) { printf("%d\n", (int)(sizeof w / sizeof w[0])); return 0; }
```

- Expected 2. Parent: refused (BUG-366). HEAD: prints 1.
- Blocking by the letter only: `F t[]`, `int16_t *t[]` and `int16_t (*u[])(int16_t)` redeclared this way give 1 in
  both trees. Fixing it once fixes all of them.
- Probable cause: `src/dcc/dcc_func.c` ~4496-4530, the extern branch overwrites the known array shape.

## Remove before landing: 264 generated files

The commit adds 12 work folders `tests/known-bugs/w-bug*-{peep,nopeep}/` with host ELF binaries, `m80.com`, `l80.com`,
`T.COM` and copies of `DCCRTL.MAC` (294 files, 358361 insertions in all).

## Faults in both trees (not blocking)

- `(z ? 0 : f)(x)` and `*(inc ? inc : 0)`: wrong results (probably BUG-434).
- `(*(F[]){ dbl, inc })(4)` crashes at run time; calls through `*`/`**` of other compound literals are refused.
- Static initializer `F g = *inc;` refused. `_Generic` refused.
- Block-scope `Fn dd;` then a call: refused. Block-scope `extern Fn zz;` with a later definition: "redefinition".
- `int16_t (*(*t[2])(int16_t))[3]` (array of such pointers) refused; `(**q)(..)` declarators (BUG-325).
- K&R parameter `int (*t[])()`; VLA parameter `(*f[n])(..)`; variadic struct arguments from calls through pointers.
- A handler set with `signal()` is never called by `raise()`.
- Accepted though clang refuses: `g[1]`, `-*g`, `~*g`, `(Fn)g`, `int a[2] = { *g, 1 }`, `struct P a = *m`, `int *p = *g`,
  `Fn a[2]`, `q = *q`. Newly accepted: `g = *m`, `q = **q` (`g = m` was accepted before).

## Clean

- 1440 random programs (typed function pointers in members, tables, parameters, inline copies, K&R, variadics, casts,
  comma, `?:`): none worse, none newly wrong, none with a bigger T.COM. T.COM has 128-byte steps, so small growth there
  would not show. About 200 hand probes gave only B1-B4.
- `tests/*.c` and `tests/*/*.c` except known-bugs: generated code identical, apart from the 3 new tests. `-g` and `-gline`
  output of `tests/*.c` also identical with the same exception.
- Invalid programs: `*g = `, `(*g)++`, `*g += 1`, `i = *g`, `switch (*g)` are now diagnosed.
- Compile time: 18 shapes, doubled sizes, no added super-linear growth. No crash or hang of the compiler.

## Z80 of calls through pointers (suggestions, not implemented)

1. `g(3)`, `cf(3)`, `l(3)`: the target is loaded, stored in a frame slot, and reloaded after the argument push
   (`ld hl,(_g) / ld (ix-2),l / ld (ix-1),h / ld hl,3 / push hl / ld l,(ix-2) / ld h,(ix-1)`). Load a global target after
   the pushes when no argument can change it: `ld hl,3 / push hl / ld hl,(_g) / call __call_hl`. Saves 12 bytes, 76 T
   and the frame slot.
2. Same for a computed target (`t[i](3)`, `p->f(3)`) with constant arguments: keep it in HL and push through DE,
   `ld de,3 / push de`. Today the high byte travels through `(ix-1)`; that is 6 bytes and 38 T, plus `ld l,a` against
   the low byte read into A.
3. `(*dbl)(3)` emits `ld hl,_dbl / call __call_hl`, while `(&*inc)(4)` is now `call _inc`. Fold the first too:
   saves 3 bytes and 14 T.
4. `F l = dbl; l(3)`: the constant is known, so this can be `call _dbl` with no slot.
5. `(i ? dbl : inc)(5)`: both arms store to a slot that is read once; leave the value in HL at the join and push the
   argument through DE.
