# Brief: fenum (BUG-191/192: a nested-block or for-init local named like a file-scope enum constant is read as the constant)

Read `~/dcc-plan/briefs/F-common.md` first (and through it `~/dcc-plan/worker-template.md`), then this brief. Differences from F-common: the base is `main` `0db55500` (S2e2 merged;
the aa047ccb base and the sibling list in F-common are STALE). One sibling worker, `s2e3` (pointer-family identity, `dcc_ast_bind_audit.c`, `dcc_mir.c`, `test_bind_id.py`), runs concurrently:
never read/build/run/git anything in `/home/dave/dcc-wt/s2e3`. S2e3 merges before or after you; whoever is second rebases (expected conflicts only in docs/tests rows).

- Batch: **fenum**. Type: fix batch. Worktree `/home/dave/dcc-wt/fenum`, branch `bind/fenum` (created by the orchestrator from `main`). Parent snapshot for RG: `git worktree add --detach /home/dave/dcc-wt/fenum-base main`, built; remove when done.
- Focus apps: `ls tests | grep -i -E "enum|shadow|blk|forsco|hide"` and pass only names that exist, plus `tfisttc tblkshd tblkhide tc89decl`. Fuzz windows: `BLK1 BLK2 FRONT`. Reserved test name: `tenumshd` (8 chars, check it does not exist). Bug numbers if you must park something: BUG-200..204.
- Bugs: BUG-191 (`tests/known-bugs/bug191.c`, `compiler-bugs.md`) and BUG-192 (`bug192.c`). Both OPEN today and identical on the parent. When fixed, move them to FIXED the way BUG-100..112 were (delete `tests/known-bugs/bugNNN.c` + baseline, keep the fixture as the new test, update the `compiler-bugs.md` rows).

## The bug

```c
enum { n = 6 };
static unsigned f(void) { unsigned r = 0; { int n = 1; if (n < 4) r = 1; } return r; }   /* clang 1, dcc 0 */
static unsigned g(void) { unsigned r = 0; for (int n = 1; n < 2; n++) r++; return r; }     /* clang 1, dcc 0: loop never runs */
```
A local declared in a NESTED BLOCK or a `for` initializer whose name equals a FILE-SCOPE ENUMERATION CONSTANT is read as the constant (`n` is 6). The same declaration at function scope is correct
(`c_if`, `c_while` in bug191.c). Renaming the enumerator makes everything correct. Identical on the parent, so the bug is not from the bind series. Also check: an enumerator declared inside a function
(`void f(void){ enum { n = 6 }; { int n = 1; ... } }`), enumerator hidden by a PARAMETER, by a nested-block `static`, by a block-scope typedef name or a nested-block local of pointer/array/struct/float type, and
a nested-block enumerator hiding an outer local (`int n = 1; { enum { n = 6 }; r = n; }` must read 6; the reverse order too).

## Where to look (hints, verify)

Nested-block locals are built into the AST before their declarations are replayed, so at `p_primary` time the symbol table has not seen them yet and the file-scope enumerator wins a lookup that should have
found the block local. The bind overlay (`ast_bind_lookup_ident`, `dcc_ast_bind_audit.c`; `AstNode.decl_id`, S2c2b) already knows the innermost visible declaration at that point. The fix is to make the
enumerator-constant substitution in the identifier path (grep the enum-constant folding in `dcc_expr*.c`/`dcc_ast_build.c`/`p_primary`, `enum_value`, `lookup_enum`, etc.) respect the innermost visible declaration:
when the overlay says the innermost visible entity for that spelling is a local/param/static (or a typedef), the enumerator must NOT be substituted; when it is an enumerator declared in a nearer scope than any variable, it must be. Bind it once, where the identifier is classified;
add no name-based recovery, no later repair, no new deferral. The replay path (function scope) must keep working; if the fix is only complete with a change in how enumerator scope is recorded in the overlay, do that.
Do NOT change `n->sym`, `n->type`, `hidden_sym` or `deferred_types` semantics for any other construct (see `reports/S2d1.md`).

## Acceptance
- bug191.c and bug192.c produce the clang values, peep/nopeep/`-g`; the new `tests/tenumshd.c` covers: block-scope and for-init locals (int, unsigned char, long, pointer, struct, float) hiding a file-scope enumerator, enumerator inside a function hiding/hidden by locals in both orders, a parameter hiding, a `static` hiding, sizeof of the local vs the enumerator, `switch (n) { case n: ... }` where `case` labels need the enumerator while a local `n` exists in the body only if valid C (otherwise skip), and a use of the enumerator before the nested-block declaration in the same block (must still be the enumerator). Baseline from clang under ASan/UBSan.
- Existing programs' output is unchanged (RG identical apart from the new test and the two former known-bugs programs); no existing perf row changes; deadcode count <= 103; if the fix orphans code, delete it in the same commit.
- Any variant failing for another reason on the parent too: capture as a gap (`~/dcc-plan/gaps/`), park with BUG-200..204 only if it is a clang-clean wrong result; do not widen scope.

## Gate
Per F-common: `gate-auto.py /home/dave/dcc-wt/fenum fenum fast <focus>` while iterating, `full` once at the end on the exact sha after `git rebase main` if main moved; `rgsplit.py` against the `fenum-base` snapshot (env unset and `--env DCC_BIND_AUDIT=1`); `fuzzsplit.py ... BLK1 BLK2 FRONT` (expected tallies BLK1 160 ok/39 limit-only/1 invalid, BLK2 171/29, FRONT 34; the new fix may only turn generator-invalid or wrong seeds into ok, report any change); ASan/UBSan build and MIR ctest.
Append-only perf row for `tenumshd` (copy the CSV to a scratch file, `runall.py --apps tenumshd --mode full --update-perf-baseline --perf-baseline-file <scratch>`, add the row by hand). One commit ending `(fenum)`, with the `Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>` trailer. Final message <=150 words: `DONE|BLOCKED fenum head=<sha> full-gate=PASS@<sha> ...` + exact history.txt line + RG/fuzz summary + perf diff has no `^-` lines.
