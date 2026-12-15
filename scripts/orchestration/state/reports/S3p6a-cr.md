VERDICT: NON-BLOCKING ONLY

Hunt review of `bind/s3p6a` head `db793cde` on parent `65b68aca` (agent cr-s3p6a, 2026-12-10). Saved by the orchestrator from the agent's final reply.

## BLOCKING findings
None.

## Compared (branch vs parent)

| Corpus | Size x modes | Result |
|---|---|---|
| `g1` (new generator, seed 1) | 1400 x 9 (plain, g, gline, stk, nonarrow, audit, ver, ver4, c), leak check | RG PASS |
| `g2` (new generator, seed 5000) | 1200 x 9, leak check | RG PASS |
| `mut1` (2500 mutants of `g1`, ~55% invalid) + `rows1` (rows 32764-32768) | 2511 x 7, leak check | RG PASS |
| S3p1 cr/cr2/cr3/cr4, S3p3a/cr, S3p6a/shapes, `h1` | 4911 x 7, leak check | RG PASS |
| Hand shapes `hn0001`-`hn0005`, `u1`, `u2` (macro, `##`, `#line`, `_Pragma`, `#include` inside a function, K&R, declarator-scope timing, inline callee/caller same-name shadowing) | 6 modes each | identical |
| `rows1`: 32765, 32766, 32767 rows | 6 modes | identical; 32767 rows gives `incomplete.rows=1` as designed |
| Timing `perf1`/`perf2` (sequential and nested same-name blocks, thousands of locals, many functions, barrier blocks) | 88 rows | max 1.10, total 1.03 |
| Timing, repo tests (`--tests`) | 2022 rows (plain, g) | max 1.375 (`trowarg.c`), total 1.010: TIME PASS |
| ASan/UBSan, generated corpora (`g1`, `h1`, `rows1`, `perf2`) | 1436 x 4 | SAN PASS |
| ASan/UBSan, mutants and older corpora (plain, ver) | 7408 x 2 | 2 findings, both also on the parent |

- Unit test: the new `RowOverflowTests` test fails on the parent (`incomplete.rows` is `None`, expected 1); all 14 tests pass on the branch.
- `verify-batch check`: clean, descends from main, 0 perf rows, deadcode exactly 103. (The `gate` line failed only because the reviewer's worktree has no gate record for `db793cde`; the worker's worktree passed it.)
- Code audit: every `AstNode` goes through `ast_new` (zeroes `rec`); the row table is never sorted in place so row indices are stable; `g_s3p1_replay` is balanced and dcc has no longjmp; overflow is flagged at the 32767th row so the largest complete function has 32766 rows and the largest `rec` is 32766, which fits a `short`; inline callee bodies are rebuilt in `g_ast_inline_arena` (`rec` 0, falls back to `find_local`); the 216-byte assert applies only under `__LP64__`.

## Non-blocking (pre-existing parent bugs, reproducers in `gaps/`)
- `gaps/S3p6acr301-blockenum-for-body.c`: valid code with a block-scope `enum` plus a `for` body using the enumerator gives `dcc: fatal: MIR emission is required`. Same on parent and branch; clang prints 42.
- `gaps/S3p6acr302-expected-arg-type-oob.c`: UBSan `index 16 out of bounds for type 'int [16]'` at `dcc_expr.c:1155`. Reproduced on the parent.
- `gaps/S3p6acr303-decl-span-aux-misaligned.c`: UBSan misaligned `DeclSpan` at `dcc_ast_build.c:2430`, on invalid code; depends on the file path length (reproduces at `probe/S3p1/cr/mut1/ts3p1_m032.c` on both trees).
- Known use-before-later-local miscompile (`u2.c`): wrong versus clang, identical on parent and branch.
- The parent front end is quadratic on thousands of nested blocks (16 s for `pg02000`); about 2000 sequential blocks also hit the parent's "function is too large to compile" fatal.

## Artefacts
- Probes, generators, logs: `/home/dave/dcc-plan/probe/S3p6a/cr/`.
- Bugs: `/home/dave/dcc-plan/gaps/S3p6acr301..303-*.c`.
- Worktrees `cr-s3p6a` (branch) and `cr-s3p6a-par` (parent) left in place.

## Not covered
- `oraclesplit` not run (byte-identical output makes a regression impossible; it could only find parent bugs).
- ASan/UBSan not run on `g2`, only `g1`.
