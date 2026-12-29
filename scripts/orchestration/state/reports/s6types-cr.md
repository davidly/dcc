VERDICT: BLOCKING

Review of `s6-types` 3fc24785 against 7b7d199e. Both blocking findings come from c47b1e16 (BUG-317),
function `ast_loads_to_function` in src/dcc/dcc_ast_support.c. Same result with and without the peephole.
Reproducers use `int16_t dbl(int16_t a) { return a * 2; }` and `char *c(int16_t a) { return cc + a; }`.

## Blocking (right on the parent, wrong code now)

1. `*&*` before a call jumps to a wrong address.
   `printf("%d\n", (*&*dbl)(5));`  clang 10, parent 10, branch crashes / prints nothing.
   Also `(**&*dbl)(5)`, `(*(&*f + 0))(5)`, `(*&*m.f)(5)`, `(*&*p->f)(5)`, `(*&*f[1])(5)`, a parameter f,
   and the macro `#define CALL(f, x) ((*(&*(f)))(x))`.
   Cause (read from the code): the `&` branch returns 1 + loads of its operand. For `&*x` the operand is the
   function itself, so the answer is that of x, not 1. The guard covers `&dbl` only.
2. A function whose result is a pointer to char or void, called through `*` of `&function`, a comma or an assignment.
   `puts((*&c)(1));`                                          clang and parent "bcdef", branch prints nothing
   `char *(*f)(int16_t); puts((*(f = c))(1));`  (f by typedef) same
   `char *(*f)(int16_t) = c; puts((*(0, f))(1));`             same
   Also `void *` results, `(*&nn)()` without a prototype, `(**&c)(1)`.
   Probable cause (inferred, not traced): `ast_call_result_type` gives int for these callees, so the depth of the
   result (1) is counted as a pointer level to load. The same functions with an int16_t result are right.

tbug317 has none of these forms.

## Non-blocking

3. BUG-319/320 is fixed only in part; the documents say it is fixed. Parent fails too:
   `int f(int c) { { int d[3]; { int q(int e); enum { X = 1 }; } } return 0; }`
   -> "internal error: declaration binding: the bind pass changed the globals". Also with `struct S { int a; };`.
   With `int z;` in place of the enum the branch compiles it (parent does not).
4. tests/diagnostics/sizeof-before-declaration.c: the second function is never checked; only the first undeclared
   operand of a file is reported (`g_diag_error_count == 0`). Alone, g() is reported correctly.
5. Host time: `(*(f+0+0...))(5)` with 1000 terms 0.21 s against 0.11 s (single runs, shared machine). Growth looks alike in
   both. No new growth in the other 13 shapes or in check-compile-scaling.py.

Wrong code or rejection that the parent shares:
6. `int32_t lfn(int16_t); (0, lfn)(3)`, `(*&f)(3)`, `(f = lfn)(3)`: the result is cut to 16 bits; float results too.
7. `int8_t h[4]; static inline int16_t f(void) { return sizeof *&h; }` gives 1, not 4 (right if f is not inline).
   Also `sizeof *p` of an inlined parameter `int16_t (*p)[5]`, and `sizeof *&v` of a VLA.
8. `typedef int8_t d[2]; { enum { d = 44 }; printf("%d", d); }` is rejected (E0403).
9. `C f = c; C *q = &f; (*q)(1)` with C a pointer to a function returning `char *` calls a wrong address. This is the
   third pointer level of BUG-323, whose text names only a parameter.
10. A generated program with VLAs of an 11-byte struct prints nothing on both builds: cr-scratch/dv/d0014.c. Not reduced.

## Checked and found right
- sizeof (A): no valid program lost a declaration or got a size that the parent had right. fa1, ia2, fb3 match clang.
  About 1,600 generated scope programs plus 300 from the earlier generators, all on the branch with DCC_BIND_AUDIT=1: no
  regression, and no audit message other than finding 3, which stops both builds without the audit too.
- Data pointers (C): about 2,150 generated programs, including VLA, parameter, static and nested forms: no regression.
- tbug316, tbug317, tbug321, tprobenb fail on the parent; tszbind and tszvlan pass on it. All six baselines equal
  clang's output, as do those of bug323 to bug325. The diagnostic is accepted silently by the parent.

## Volume and gaps
About 7,500 programs compared (clang, branch without and with peephole, parent without). In the random callee sets about
half are rejected by both builds, so those say less than their number.
Not covered: perf_baselines numbers, the test suite, -g / -fstack-check / module builds, the parent with peephole,
Windows, the host test mir_verify. In early scope batches the differences shared by both builds were mostly my
generator reading BUG-298; I sampled the later ones and did not examine every one.

Generators and reproducers: /home/dave/dcc-wt/cr-scratch (gfn*.py callees, gdat.py pointers, gsc.py scopes, run.py runner).
