BLOCKING

Review of 02e67cca..482fe8d4. Three blocking findings, all at file scope, from commits aa3e4aff (BUG-369) and 482fe8d4 (BUG-368).
The other three commits (kview-gen, the token pre-check, `decl_pos`) are clean in everything tested.
All results below are the same with and without the peephole pass, unless noted. Programs need `<stdint.h>` and `<stdio.h>`.

## 1. BLOCKING: a later declarator takes the typedef facts of a parameter list or initializer (aa3e4aff)

`parse_function_or_global()` resets `type` for each declarator, but `g_typedef_*` keeps what the previous declarator's
parameters, casts or `sizeof` left. On the parent the pointer was in the base type, so `pointer_over_array_typedef` was true
and the leaked dimensions were ignored. Now the next plain declarator becomes an array.

Right on the parent, rejected on the branch:

    typedef int16_t row[3];
    int16_t buf[9] = {0,1,2,3};
    int16_t *a = (int16_t *)(row *)buf, n = 7;
    int main(void) { printf("%d %d\n", a[2], n); return 0; }

    clang 2 7    parent 2 7    branch error DCC-E0906: array initializer list expected near '7'

The same with a function: `int16_t *f(row *r), n = 7;`, `const char *name(row *r), *t = "x", c = 65;`,
`char *f(int16_t k), c = 5, *g(row *r), d = 6;`, `int16_t *f(row r), n = 7;`, `static int16_t *f(row *r), n = 7, m = 9;`.

Right on the parent, wrong value on the branch:

    typedef int16_t row[3];
    int16_t *f(row *r), n;
    int16_t *f(row *r) { return *r; }
    int main(void) { puts(n ? "set" : "zero"); return 0; }

    clang zero    parent zero    branch set

    char *a = (char *)(row *)0, c;      /* if (c) is taken: clang and parent zero, branch set */

Rejected by the parent, wrong value on the branch:

    typedef struct S { int16_t x, y; } St;
    St *f(row *r), *a, v;
    St *f(row *r) { return (St *)*r; }
    int main(void) { a = f((row *)buf); printf("%d\n", a[1].y); return 0; }     /* buf = 0,1,2,3,.. */

    clang 3    parent error DCC-E1002    branch 7

Trial fix, in a scratch copy only: `typedef_parse_save()` before the declarator loop of `parse_function_or_global()` and
`typedef_parse_restore()` at the start of each round. It repairs every program of this section. With it all 876 lists that
compile, out of 900 random declaration lists, give the same code as the same declarators written one by one; without it 67 do
not, and 4 more are rejected. It also repairs forms that are wrong on the parent (`row *f(int16_t), x, *p;`, `int16_t *f(Fn *g), b = 5;`).
It does not repair findings 2 and 3.

## 2. BLOCKING: a global function pointer whose result type is a typedef of a pointer to an array (482fe8d4)

The parameter list used to clear the array facts of the result's typedef. Now they are restored, and file scope takes the
function pointer for an array of 2 or 3.

    typedef struct S { int16_t x, y; } St; typedef St sar[2]; typedef sar *Sp;
    int16_t buf[8] = {0,1,2,3};
    Sp f(void) { return (sar *)buf; }
    Sp (*n)(void) = f;
    int main(void) { Sp q = n(); printf("%d\n", (*q)[1].y); return 0; }

    clang 3    parent 3    branch error DCC-E0906: array initializer list expected near 'f'

    typedef int16_t row[3]; typedef row *Rp;
    Rp (*n)(int16_t);
    int main(void) { puts(n ? "set" : "zero"); printf("%d\n", (int)(sizeof n == sizeof(char *))); return 0; }

    clang zero 1    parent zero 1    branch set 0

`n = f;` is rejected (DCC-E1002). `static`, `extern` and arrays (`Sp (*n[2])(int16_t) = { f, f };`, then `n[k](1)`) fail too.
In the table 40 programs with a result `Sp` were right on the parent and are rejected now; 80 more with row and grid pointers
printed a wrong value on the parent and are rejected. Block scope, members, parameters and casts did not change.
`Sp (*n)()` with empty parentheses is rejected by the parent too: the early return never cleared the facts.
Idea, not tested: file scope should not use the typedef's array dimensions when `parse_funcptr_declarator()` read a function
suffix (`g_funcptr_return_type != 0`); that would repair the `()` form as well.

## 3. BLOCKING: file-scope arrays and pointers of a function typedef now compile, and calls through `*` go wrong (aa3e4aff)

The parent rejected every `Fn *t[]`, `Fn **p` and `Fn *o = f`. The branch accepts them and lets known bugs through (BUG-317,
and the same loss of the prototype behind a pointer). By the rule for fixes that accept more programs this blocks.

    typedef int16_t Fn(int16_t);
    int16_t inc(int16_t x) { return x + 1; }
    Fn *t[2] = { inc, inc };
    int main(void) { printf("%d\n", (*t)(5)); return 0; }

    clang 6    parent error DCC-E1102: expected ';' near '['    branch 3136 (a wild call; the number varies)

    Fn *o = inc, **p = &o;     /* (*p)(5): clang 6, parent error DCC-E1102, branch no output at all */

Wrong or no output on the branch, all rejected by the parent (results int16, int32, uint8, float, void parameters, structs):
- array `Fn *t[]`: `(*t)(5)`, `(*(t + 1))(5)`, `(**(t + 1))(5)`, `(*(t + k))(5)`, `(*&t[1])(5)`
- pointer `Fn **p`: `(*p)(5)`, `(**p)(5)`, `(*(p + 1))(5)`; also a local `Fn **pp = t;` with `(*pp)(5)`
- array of those, `Fn **r[]`: `(*r[1])(5)`, `(*(*(r + 1)))(5)`
- pointer to the array, `Fn *(*pt)[2]`: `(*pt)[0](5)` and `(**pt)(5)` with an int32 or float result (34469 for 100005; 0 for 12)

Right on the branch: `t[0](5)`, `t[k](5)`, `(*t[1])(5)`, `(*t[k])(5)`, `p[0](5)`, `p[1](5)`, `o(5)`, `(*o)(5)`, `(k ? t[0] : t[1])(5)`,
loads, stores, comparisons, sizes and steps of the table, `extern Fn *t[]`, and functions that return `Fn *`.
Clear errors: `(**t)(5)`, `Fn *(t[2])`, most forms with a struct pointer result.
The parent has the same wrong values for the spellings it accepts (`int16_t (*t[2])(int16_t)`, `Fp t[2]`, a local `Fn *t[2]`).
Ways out: fix BUG-317 and the call through `*` of a pointer to a function pointer, or make these calls an error. Advice in the
message can name `t[0](...)` and `p[0](...)`: both gave the right value.

## Not blocking: faults of the parent too, not found in compiler-bugs.md

    int16_t a = 300;
    static inline uint8_t g(void) { if (a) return a; return 5; }
    int main(void) { int16_t t = g(); printf("%d\n", t); return 0; }
    clang 44    parent 300    branch 300
The result of an inlined `if` / `return` chain is not converted to the function's type (a single `return` is right, BUG-360).

    int16_t rr(row *r) { return (*r)[2]; }      /* buf = 0,1,2,3,4,5 */
    int main(void) { printf("%d\n", rr((row *)buf + 1)); return 0; }
    clang 5    parent 3    branch 3
A step of a row pointer cast in an argument counts elements (near BUG-284, which is about differences).

`Rp (*n)() = f;` at file scope: DCC-E0906 on both (see finding 2).

## Tested

Values, branch and parent against clang (nopeep; "both" = also peep):
- Function typedef arrays and pointers at file scope: 722 programs (result type x declaration x callee spelling or use). Finding 3.
- Function pointers: 14 result types x 11 parameter lists x 17 scopes = 2618 programs, 154 of them rejected by clang. Finding 2.
- Hidden names (own generator genh.py, seeds 71 and 72): 400 programs, 21 rejected by clang, 375 right on both, 4 wrong on both.
- By hand: about 100 programs, more than half of them in both modes: qualifiers, struct, union and enum definitions, initializers,
  K&R, block functions and externs, macros with several declarations, labels, `goto`, code after `return`, narrow results in
  arrays and registers, tags and enumerators of one name.
- The changed exact kernel: 77 variants of tsretmem.c. 64 right on both, 12 not usable, 1 reads an uninitialized variable.
  The view needs a 128-bit digest of the function; no wrong match was found.

Generated code, branch against parent:
- genh.py, seeds 71, 72, 81 to 84: 1600 programs, all byte-identical (also 200 with -c and 200 with -g). So no lost narrowing,
  no larger frame and no other binding of a name in that corpus.
- 43512 single file-scope declarations with one use each: 2741 differ, all in declarations of a function typedef or of a function
  pointer with typedef facts. No other single declaration changed, qualifiers, `static`, `extern` and definitions included.
- Declaration lists against single declarations: 900 at file scope (finding 1), 560 in blocks, 560 in structs (no difference).

Compile time: 10 shapes at 200 to 1600 items (nested declarations, loops, names without prototype, long bodies, many functions,
long lists, typedefs, blocks), dcc only. Branch and parent agree within noise; shapes that hit a table limit stop earlier.

## Not tested

The test suite, diagnostics, known-bugs and prepush runs (they run elsewhere); sanitizers on dcc; the content of -g debug output;
bank and ROM options; stack-check code; check-compile-scaling.py; dccpeep time; kview-gen.py was only read, not run.

Generators: /home/dave/dcc-wt/scratch-rv-s6h (gen1.py, gen2.py, genh.py, split.py, splitb.py, single.py, scale.py, tri.py, maccmp.py;
hand programs in h2 to h9).
