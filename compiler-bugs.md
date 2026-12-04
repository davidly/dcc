# dcc compiler bugs

## Open bugs

### Macro rescanning through another macro's argument

A self-referential macro can expand again when it reaches the rescan through
another macro's argument. Pre-expanding arguments as text loses the
suppression mark on the inner invocation.

```c
int f(int x) { return x * 10; }

#define f(x) (f(x) + 1)
#define g(x) f(x) * 2
#define MAX(a, b) ((a) > (b) ? (a) : (b))

g(g(1))             /* expected 442, dcc produces 482 */
MAX(f(1), MAX(2, 3)) /* expected 11, dcc produces 12 */
```

Direct self-reference is covered by [tmacrec.c](tests/tmacrec.c). The
remaining case needs suppression to survive argument substitution.

### A for-init declaration hides an outer pointer

When a `for` initializer declares a byte variable with the same name as an
outer pointer, dcc checks assignments against the pointer type and reports
DCC-E0920.

```c
#include <stdint.h>

static int16_t *p;

void f(void)
{
    for (uint8_t p = 1; p < 2; ++p) {
        p = 2;
    }
}
```

## Clang-oracle regressions

| Finding | Fix | Regression |
| --- | --- | --- |
| BUG-096, seed 2 | Accept 32-bit subscripts on function-pointer arrays | [tfpwidx.c](tests/tfpwidx.c) |
| BUG-097, seed 5 | Scale wide pointer offsets once at the target address width | [tptrwoff.c](tests/tptrwoff.c) |
| BUG-098, seed 15 | Run nested initializers at their declarations, including in full debug builds | [tdbgin.c](tests/tdbgin.c) |
| BUG-099, seeds 2010 and 2087 | Use the inner declaration's type in nested compounds | [tblkhide.c](tests/tblkhide.c) |
| Integer seed 282623 | Give generated peephole labels unique names | [test_dccpeep_reload_labels.py](scripts/tests/test_dccpeep_reload_labels.py) |
| Float seed 418814 | Preserve float division through type repair | [tfincdiv.c](tests/tfincdiv.c) |
| Integer seeds 5843 and 8128 | Parse expression statements that start with a literal | [tlitstmt.c](tests/tlitstmt.c) |
| Float seed 1102 | Bind a for-init scope to the declaration captured for that loop | [tforscop.c](tests/tforscop.c) |
| Integer seeds 411, 1182, 4166, 5013, and 7315 | Preserve lexical bindings and pointer types through deferred declaration replay | [tstatshd.c](tests/tstatshd.c) |
| Integer seed 4035 | Compare deferred block pointers as unsigned addresses across `0x8000` | [tptrbnd.c](tests/tptrbnd.c) |
| Integer seed 41 | Sign-extend character literals outside `#if` | [tfuzzcon.c](tests/tfuzzcon.c) |
| Integer seed 46 | Keep a wide offset-0 compound-literal member whole when the type fallback came from a zero-fill | [tfuzzcon.c](tests/tfuzzcon.c) |
| Integer seed 52 | Fall back to runtime code for constant division by zero in speculative local initializers | [tfuzzcon.c](tests/tfuzzcon.c) |
| Integer seed 65 | Drop a support probe's VLA allocation whose hidden slots differ from the replayed declaration | [tfuzzcon.c](tests/tfuzzcon.c) |
| Integer seeds 70 and 74 | Treat a comma operator in an array bound as a variable-length bound | [tfuzzcon.c](tests/tfuzzcon.c) |
| Integer seeds 84, 109, 333 and 381 | Give `*&x` the type of `x` so compound assignment and `>>=` through it are unsigned or 32-bit | [tfuzzblk.c](tests/tfuzzblk.c) |
| Integer seeds 134 and 257 | Step `++(*&q)` on a nested-block pointer by its element size | [tfuzzblk.c](tests/tfuzzblk.c) |
| Integer seeds 249 and 330 | Scale pointer differences involving nested-block pointers and VLAs by the element size | [tfuzzblk.c](tests/tfuzzblk.c) |
| Integer seed 222 | Compute `q[i] op= v` and `*(q+i) op= v` at full width for nested-block pointers to 32-bit elements | [tfuzzblk.c](tests/tfuzzblk.c) |
| Integer seeds 293 and 295 | Harness: do not judge stack-unchecked builds of a program that exceeds the stack limit | [test_clang_oracle_campaign.py](scripts/tests/test_clang_oracle_campaign.py) |

For BUG-096 through BUG-099, all reported seeds passed seven compiler
configurations. The wider campaigns found zero mismatches across 602 seeds,
and both strict regression suites passed with no performance regressions.

## Performance follow-up

The 2026-11-26 measurement for `a1` showed that forcing the regional
emitter produced correct output and used roughly six times the default cycle
count. The default also produced smaller executables in both peephole modes.

```sh
DCC_MIR_PREFER_REGIONAL=1 python3 scripts/runall.py --apps a1 --mode full
```

## Tracking new bugs

Use the [known-bug workflow](tests/known-bugs/README.md) to park a reproducer
with a host-proven baseline. Add a `## BUG-NNN` section before the regression
table and a row below so `scripts/bug-issue-body.py` can draft the issue. Link
the bug ID to its section and use `—` for an issue number that has yet to be assigned.

| Bug | Issue | Kind | Defect |
| --- | --- | --- | --- |
