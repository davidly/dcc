VERDICT: NON-BLOCKING ONLY (re-check at 872a9130; the review at 65599fab was BLOCKING)

## Re-check

Branch bind/s4f at 872a9130, parent ca638310. B1, B2 and S4fx01 are fixed. No new blocking finding.

| Corpus | Size x modes | Result against the parent |
|---|---|---|
| `c/h3` new shapes (`genh3.py`) plus the B1 and B2 reproducers | 203 x default, nonarrow, nopeep | ORACLE PASS: 62 OK, 107 FIX, 27 SAME-WRONG, 7 without an oracle (my programs are invalid) |
| `c/h3` file-scope and sign-extension shapes, `-g` and `lines`, branch only | 43 x 2 | only shapes the parent also rejects, or invalid programs |
| `c/m3` mutants of the new shapes, `-g` and bind audit | 250 x 3 | no file goes from accepted to rejected; no `#d` leak |
| `c/t2` 400 and 800 lines, one local run each | 5 x 1 | nothing near 3x (worst 159 ms against 121 ms) |

`c/h3` covers typedef-named objects from macros, short and long headers, `T T = sizeof(T)`, several declarators, inner typedefs, braced
initializers in the narrowing look-ahead, K&R definitions, and prototypes or definitions followed by globals.

Tests: `tpeepsxt`, `ttdhide`, `tbug196`, `tbug205` and `tbug209` fail on the parent; `tbug210` and `tbug213` pass there, as the commit message
says. All seven baselines equal clang's output. `verify-batch.py check` says VERIFY OK.

Non-blocking:

- `pass_fold_const_sign_extend` checks A and carry, but the removed `sbc a,a` also sets Z, S and P/V. By reading only; no wrong output seen.
- The timing shape for that pass (`sx*`) never triggered the fold, so its cost with many matches is not measured.

Parent bugs, unchanged by the branch:

- `gaps/S4fx05-braced-init-names-later-sibling.c`: in a nested block, `a[2] = {1, w}, w = 5` and `a = w, w = 5` do not read the outer `w`.
  Two separate declarations, or the same line directly in the function body, are right. BUG-210 as documented covers function level only.
- `gaps/S4fx04-funcptr-param-named-typedef.c`: `int32_t (*fp)(T T, U U);` is rejected (also in a function typedef or a struct member).
- `gaps/S4fx06-mir-emission-lookahead.c`: valid program, `fatal: MIR emission is required`. Not reduced.

## First review (65599fab)

Branch bind/s4f at 65599fab, parent ca638310. Probes: `~/dcc-plan/probe/S4f/cr/` (generators `gen*.py`, corpora `c/`, logs `*.log`,
short reproducers `r/`).

## BLOCKING

**B1. A nested-block or for-init object named like its own typedef is rejected.** Valid C that the parent compiles and runs correctly.

```c
#include <stdio.h>
typedef struct { int m; } Node;
int main(void) { { Node Node = {7}; printf("%d\n", Node.m); } return 0; }
```

Branch: `error DCC-E0531: type expected near 'Node'`. Parent and clang: 7. (`r/tdself.c`, with and without dccpeep.)

Also regressed (`c/h2`, `c/h`): `{ T *T = gl; }`, `{ T T[2]; }`, `{ static U U = 200; }`, `{ T q = 5, T = 70000L; }`, `{ T (*T)[4]; }`,
`for (T T = 0; T < 3; T++)`, `for (T a = 1, T = 3; ...)`, the same shapes in static inline functions. `h025` is `{ T; T q; }`, a constraint
violation that clang only warns about; it regressed too, but it is not valid C. Declarations directly in the function body work, and so do
parameters.

Cause (from reading the code; I did not test a fix): `ast_block_decl_pos` returns the start of the declaration span, not the position of the
declarator. The span is already pushed when its own base type is parsed, so in `find_type_name` that start is later than the typedef and the
typedef counts as hidden inside the specifiers that use it. `tests/ttdhide.c` covers `T T` only as a parameter, so it does not see this.

**B2. After a prototype or definition with a parameter named like a typedef, the next file-scope declaration that starts with that typedef is
rejected.** The parent and clang accept it and print 5. This is an ordinary shape, more likely in real code than B1.

```c
#include <stdio.h>
typedef long T;
int f(T T);
T x = 5;
int main(void) { printf("%ld\n", x); return 0; }
```

Branch: `error DCC-E1102: expected ';' near 'x'`. (`r/stale5.c`; `r/stale3.c` has a definition followed by `T g(void)`, `r/stale1.c` takes the
typedef from a header, `r/stale4.c` mixes both. A local of a function body, `r/stale2.c`, does not do it.)

Likely cause (read, not tested): the parameter symbols stay in `locals` until the next function resets `g_frame.nlocals`, and
`find_type_name` asks `find_local` at file scope too. `tests/ttdhide.c` misses it because each function there starts with `static void`.

## Compared

Oracle = clang with ASan/UBSan. No run had more than 322 programs in total over the three hosts.

| Corpus | Size x modes | Result against the parent |
|---|---|---|
| `c/h` hand shapes (typedef, narrowing, in-place step, byte compare) | 189 x 2 | 2 files REGRESSION, 9 DIFF-WRONG (rejected by both or wrong on the parent, now rejected): all B1 |
| `c/h2` hand shapes (includes, `T T`, 32-bit compare edges) | 60 x 2 | 12 REGRESSION, 4 DIFF-WRONG: B1, and B2 for `i001` |
| `c/a` random hiding | 300 x 2 | no REGRESSION, 28 FIX, 112 DIFF-WRONG; see note |
| `c/m0`, `c/m1`, `c/m2` one hiding case each | 159 x 1, 300 x 1, 300 x 2 | PASS |
| `c/r` enumerator hidden by an object | 322 x 1 | PASS |
| `c/b` backend and narrowing | 300 x 2 | PASS |
| `c/b2` backend and narrowing, new seed | 300 x 3 (default, nonarrow, nopeep) | PASS |
| `c/b2` sample, `-g` with dccpeep and `lines` | 40 x 2, branch only | no failure that the default build lacks |
| `c/m` mutants, rc and diagnostics (rgsplit) | 300 x 5 | rc 0 to 1 in 17 files, all B1; other text changes follow from typedef hiding |
| `c/a` raw output, audit and verify modes, leak check | 300 x 5 | same rc in every mode, no `#d` leak |
| `c/a` sansplit | 300 x 4 | PASS |
| `c/t` compile time, 9 shapes up to 240 declarations | 36 x 3 | see Timing |

Note on `c/a`: in 76 of the 112 files both compilers reject the program with different messages, which I did not go through one by one. In
the other 36 the branch compiles and the output is wrong. I sorted those by source pattern: 17 contain
`sizeof(...) > sizeof(int)`, where the oracle's 32-bit int makes the comparison meaningless, 17 a pointer to array or `k[z.r]`, which fail on
the parent alone, and 2 the enumerator bug below. That is attribution by pattern, not a reduction of each file.

New tests: `tfortyp` and `ttdhide` fail on the parent and pass here; `tbytestp` and `tcmp32k` pass on both, as intended. All four baselines
equal clang's output.

## Timing

timesplit on bee, 5 rounds: TIME PASS. Largest ratio 1.49 (`td240.c`, 240 typedefs each hidden once), total 1.031, over the 85 of 108 rows
where the parent takes at least 20 ms. In plain mode the total is 0.959.

## Non-blocking

- `verify-batch.py check` reports `VERIFY FAIL: clean`: `scripts/orchestration/prove-parent-tallies.json` is modified in the worker's worktree.
- `ast_lookahead_siblings` does not count braces, so `int i, a[2] = {0, w}` records `w` as a declarator, and it gives `b[2][3]` the type of a
  one-dimensional array. By reading only; the probes for it (`c/h/n*`) gave correct output.

## Parent bugs seen (unchanged by the branch)

- `gaps/S4fx01-peep-wide-const-loop.c`: `while (2147483647L < u)` in a longer function gives -1 instead of 0 with dccpeep, right without.
- `gaps/S4fx02-mir-emission-required.c`: valid program, `fatal: MIR emission is required`. Not reduced.
- `gaps/S4fx03-struct-member-named-typedef.c`: `struct { int16_t T; T u; }` in a block, same fatal. The member name does not hide T, so it is valid.
- `r/englob.c`: a function-scope enumerator that hides a global object reads the global (like the existing `S3p1x252`).
- Two-dimensional arrays in a nested block: `**z`, `*z[1]`, `(*(z + 1))[2]` rejected, `sizeof *z` wrong. Pointer to array: `(*z)[1]`, `z[0][2]` wrong.

## Not covered

The tests corpus in raw-output modes, dead code count, perf baselines, stack-check output on valid programs apart from the 40-program sample,
inline asm and local subroutines in `peep_values_dead_after` (read only), bit-field and VLA for-init names.
