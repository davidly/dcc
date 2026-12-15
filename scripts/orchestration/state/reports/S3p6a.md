# S3p6a Phase 0: identity flip of the real and initializer arenas

Base `190d5402` (bind/s3p1 head). Prototype: scratch patch `probe/S3p6a/s6a.patch` (468 lines, 11 files; 249 of the added lines are in `dcc_s3p1.c`, most of them counters and inventory). Env-gated by `DCC_S6A` (1 count, 2 USE the record answer, 8 flip the four readers, 16 print disagreements, 32 also USE in barrier classes (non-neutral), 128 USE at `ast_ident_symbol`). Default when unset is 11 (used for cost). Evidence is in `probe/S3p6a/`: `census3.merged.txt`, `census4.merged.txt`, `rg3.log`, `ts1.tsv`, `fz1.log`, `inv.txt`, probes `ubl1 forsw1 hid1 q2a q2b`.

## Verdict: GO-WITH-CHANGES

The record identity can be given to every ident of the real (bind) and init arenas. It agrees with the name answer on 99.98% of idents; the rest are exactly the S3p2 barrier classes, where USE changes the MAC. So S3p6a is output-neutral only if it narrows to four direct readers + a `rec` on the node, and keeps the old answer, with a counter, in the barrier classes, inline clones and scan 1. It deletes essentially nothing (G5): deletion waits for S3p6c.

## Q1 Inventory

The six readers named in r5b (line numbers on this base):

| site | arena/pass | needs | identity available | S3p6a |
|---|---|---|---|---|
| `dcc_ast_capture.c:~288` ("cap") | real/bind, gen | the local `Sym` (type, storage) | `rec` -> row -> `Sym` via `s3p1_pos` | flip |
| `dcc_ast_sizeof.c:~273` ("szcnt") | real, gen | local `Sym` (sizeof of array count) | same | flip |
| `dcc_ast_sizeof.c:~910` ("szfor") | real, gen | local `Sym` of the for target | same | flip |
| `dcc_mir.c:~1961` ("mir") | real, gen | local `Sym` | same | flip |
| `dcc_mir.c:~2061/~2279` (`local_name_declared_in_function`, `inline_boolean_global`) | inline clone | "does the caller declare this name" | none: clone nodes carry no record; S3p4 clone map | NOT flipped |
| `dcc_array_narrow.c:~1180` | narrowing | dependency Sym | record not set during narrowing | NOT flipped (S3p6b) |

Other by-name resolutions, from a local 115-test sample that counted calls (`inv.txt`, 291 distinct call sites hit):
- `find_local`: 29 sites by grep, only 10 reached. The hot one is `dcc_func.c:2014` (param install check, out pass, ~11k calls). `dcc_mir.c:1475/1401/1545/6618`, `dcc_func.c:502/1875`, `dcc_ast_capture.c:390/545` (temp names), `dcc_fold.c:287` are cold or name-synthetic. They need a Sym by synthetic name, not an ident identity.
- `find_sym`: 82 sites reached. Dominant: `ast_ident_symbol` (`dcc_ast_build.c:123`, ~500k gen / 38k scan1 / 28k narrow / 30k out) and the ident build (`:912`); then `dcc_ast_classify.c`, `dcc_ast_support.c`, `dcc_ast_stmt_classify.c`, `dcc_ast_metadata.c:244`, `dcc_mir.c:1796`, `dcc_expr.c:1239`, `dcc_licm.c:324`. These are T1-style readers of `find_sym(node->sval)`.
- `find_global`: 199 sites, almost all post-lowering MIR names (`dcc_mir_spilled_cfg.c` 1.4M calls). They are not ident identity. Out of scope.
- `local_name_declared_in_function` (`dcc_func.c:1159`): not hit in the sample; callers are the two clone sites above.

New finding (census4, `DCC_S6A=5`, counts `ast_ident_symbol` against the record): in gen `live.same` 1.45M, `none.same` 1.73M, `live.DIFF` 76.6k, `unborn.DIFF` 82; scan1/out/narrow are `norec`. So when `ast_ident_symbol` is called after the ident build, the name answer and the record answer differ on about 2.4% of idents. I did not classify these (probably post-pop or pending-block-decl queries, i.e. the `hidden_sym` machinery). Conclusion: the `ast_ident_symbol` readers are NOT safe to flip in S3p6a; they are the S3p6b/c material and need their own classification first.

## Q2 Mapping ident -> record

- At ident build (`p_primary`, after `resolve()`), `rr = range_lookup(sval, n->pos)` over the sorted records (`n->pos` is the ident token start). This costs one binary search per ident.
- Store `n->rec = 1 + row index` (or -1 for "record says not a local": no row, or `K_BLOCKFN`) in a `short` that fits in the tail padding. `sizeof(AstNode)` stays 216.
- `rec` is set only in the GEN pass, in `g_ast_arena` / `g_ast_init_arena`, not during narrowing, and not when the function is `incomplete`. `ast_new` zeroes it.
- Record -> live `Sym`, no new Sym field: scan `locals[nlocals-1..0]` for `Sym.s3p1_pos == row->pos`; fall back to `ast_bind_overlay_find(name)`. For nested-block locals the node already has `decl_id > 0` and `n->sym == NULL`; that agrees iff `bd->r.s3p1_pos == rr->pos`.
- Relative to the real build: block-local declarations are captured as pending `AST_DECL` spans and installed in `locals[]` only at emit time, which is why the guess needs `ast_block_decl_hides`/`hidden_sym`. Records exist after scan 1, so by ident build in the GEN pass the record is always ready. Function-level locals are `did=0` (live `locals[]`); the init arena is `sym=1 did=0`; statics have no position key but get a row from S3p1.

## Q3 The flip

- Ident build (`dcc_ast_build.c`): `s6a_ident(n, ar)` before `s3p1_use` sets `rec`, classifies (live.bound, live.loc, none.glob, none.enum, enum.enum, none.none) and, with USE, replaces `n->sym` with the record's live Sym when the answer differs and the class is not a barrier class.
- Four readers call `s6a_reader_local(node, site)`: record answer if `rec` is set (counter `<site>.live.same|none.same|unborn.same`), else the old by-name call (counter `fallback.norec.<pass>.old`). A DIFF counter exists and was 0 everywhere.
- Fallback causes (counter `s6a.fallback`, from `census3`):
  - Inline-expansion clones: 26 (cap) + 26 (mir) in 3 files (`attnc11`, `forint`, `tinline`). Path: S3p4 clone map.
  - Scan 1: 357 in cap (later step; the record does not exist before scan 1 ends).
  - Barrier-class idents (not a reader fallback but a USE exclusion): 106 uses, listed below. Path: S3p6b/S3p7.
  - The prototype does not make the by-name path disappear: it stays until S3p6c, as the brief requires.

## Q4 Corpus

Census: tests + BLK1/BLK2 via `fuzzsplit.py CENSUS`, ~3633 compiles.

- Bind arena: 545.6k idents agree (live.bound 28.7k, live.loc 225.6k, none.glob 284k, none.enum 6.0k, none.none 19, enum.enum 1). 106 disagree, all barrier classes: tagblock 94 (79 unborn.none in 7 functions, 13 live.none, 2 live.hidden), funcptr 10, extern 1, array 1. "unborn" occurs only in tagblock blocks.
- Init arena: 92.6k idents (35.6k live.loc, 54.4k none.glob, 2.6k none.enum, 34 enum.enum): 0 disagreements.
- Readers: 0 DIFF anywhere (`cap` 373 live.same, `mir` 192, `szcnt` 16, `szfor` 12819 live.same).
- RG (`rgsplit`): with barrier classes excluded from USE, byte-identical over 5665 files (tests, diagnostics, mir-clobber, plus extras `S3p1/cr cr2 cr3`, `S3p3a/cr`) x 8 modes (plain, g, gline, stk, nonarrow, verify, `audit:@DCC_BIND_AUDIT=1`, `s11:@DCC_S6A=11`). The default is on, so plain also exercises the flip. PASS.
- With USE also in barrier classes (bit 32): 315 files differ in every mode (198 `cr2/m6`, 57 `rjm`, 48 `rj`; plus 6 tests: `tbdos tbios tblkdtag tblkhide tforsco tgnarly`). This confirms the barrier classes must keep the old answer in S3p6a. For `tblkdtag`/`tblkhide` the NEW output still equals clang, so both are defensible; `tforsco`/`tgnarly` are not clang-compilable.
- Fuzz windows (default-on): BLK1 161 ok / 39 limit-only, BLK2 171 / 29, FLT 118 + 2 INVALID, FRONT 34: equal to the parent tallies (`fuzzsplit` PASS).
- Own shapes (`ubl1 forsw1 hid1 q2a q2b`; for-init, switch-scoped locals, use before a later same-name local, hidden arrays/pointers, nested-block shadowing, enum constants): MAC byte-identical to the base in all modes. Oracle (clang): `forsw1`, `hid1` SAME. `ubl1` f1 (`int a = g; int g = 7; return a+g;`): dcc 7, clang 12, OLD wrong. It is the known use-before-later-local class (r05/r21/b2/b4/b6): the prototype keeps the old answer, as required, and it is a named S3p7 change. The miscompile is downstream of identity (MIR lowering re-resolves by name; the live and the range lookup both give the global at the first use).
- Not exercised as separate probes (covered only by corpus tests, no dedicated shape): K&R params, macro-expanded declarators, compound literals in initializers, string-literal initializers, local externs beyond the one corpus case. A Phase 1 prove file should add them.
- Fuzz `tgnuexpr.c` gives 3 errors in the census driver in all configs; not verified on the base (probable parent behaviour).

## Q5 Name-path behaviours S3p6a must reproduce

1. `hidden_sym` / `ast_block_decl_hides` / `ast_block_decl_binding` / `ast_block_enum_value` (`dcc_ast_build.c` ~3199): the guess for a pending block declaration. The record answer agrees on all non-barrier classes. S3p6a reproduces it by reading the record only where it agrees; T1 showed that flipping hidden/unseen cases to true types changes output (`flip_unseen`, `flip_hidden`, an M6 shift-widening reader bug). Keep the old guess for deferred/hidden cases until S3p7. Probe `hid1` h1-h6 is SAME vs clang.
2. Default-int for undeclared names: not an identifier-identity question (record says "none": `none.none`, 19 uses).
3. `local_name_declared_in_function`: whole-function by-name answer, conservative (returns 1 when the ident-count table is full). Belongs to the clone map (S3p4/S3p7); stays.
4. Use-before-later-local: named S3p7 change (OLD wrong, clang 12 vs 7).
5. Barrier classes (tagblock / funcptr / extern / array): record answer differs; keep old, count.

## Q6 Cost

`timesplit.py` on bee (exclusive): `--tests --extra path` (1007 files incl. a 30-deep and a 250-wide pathological function) x 3 rounds, prototype default-on (an upper bound, since it includes the inventory wrappers): median 1.008, p90 1.127, max 1.396 (`ttrig.c`), total 1.007. PASS. `deep1` 1.049, `wide1` 1.003. RSS for `tcapblk`: 74.9 MB vs 74.2 MB (+1%). No node growth.

## Q7 Plan

- Size: about 120 LOC in `dcc_s3p1.c` for a production version (without inventory and counters), ~10 LOC across the four reader sites, 1 `short` in `AstNode`, 1 `ast_new` line, 1 hook in `p_primary`. 0 deletions.
- Hunk order: (1) `rec` field + `ast_new`; (2) record -> Sym join helper + classifier in `dcc_s3p1.c`; (3) hook in the ident build, set `rec`; (4) the four readers; (5) counters under `DCC_BIND_STATS`; (6) verify env: abort on an unclassified mismatch.
- Deleted in S3p6a: nothing. The by-name guess stays as a counted fallback. Orphaned only in S3p6c: `ast_block_decl_hides`, `hidden_sym`, the bind overlay and the by-name `find_local` calls at the four readers.
- Split: one batch is feasible (small), but a cleaner split is S3p6a1 (init arena + `rec` + readers; 0 disagreements) and S3p6a2 (real arena + barrier classes kept on old answer + counters).
- Phase 1 gates: `prove.py`; gate full; RG in 5 modes + `audit:@DCC_BIND_AUDIT=1` + verify (zero byte diffs); fuzzsplit BLK1 161/39, BLK2 171/29, FLT 118/2 INVALID, FRONT 34; perf zero-diff; deadcode 103; MIR host tests 7/7; debugger host tests 10/10; the S6A counters in the `bind-stats` expected output.
- Risks: stale `rec` (arenas are per function; inline-arena nodes persist and never get a `rec`, so they always fall back); S3p1 rework 3 (`nstrings`/`nasm_names` replay restore) is still pending and does not change the table API; `incomplete` functions must fall back; the 2.4% `ast_ident_symbol` disagreement (unclassified) would bite any later flip of those readers.
- Next for S3p6b+: classify the `ast_ident_symbol` DIFFs; remove barrier classes (S3p2 tagblock/funcptr/array/extern); inline clone map (S3p4) so the 52 gen fallbacks go to 0; scan-1 readers; narrowing readers.

## Gates

| gate | result |
|---|---|
| G1 | PASS: every real/init ident gets a record identity; the 106 barrier uses are enumerated and kept on the old answer. |
| G2 | PASS with named classes: equal except barrier classes (reproducers in `cr2/m6`, `tblkdtag`, `tblkhide`; both defensible) and use-before-later-local (OLD wrong, S3p7, kept). |
| G3 | PARTIAL: fallback is not 0 on valid files (inline clones 52, scan 1 357, barrier 106); each cause is listed with a path. |
| G4 | PASS: RG byte-identical, fuzz tallies equal, 0 reader DIFFs. The `ast_ident_symbol` DIFFs are unclassified but not flipped. |
| G5 | Honest: deletion waits for S3p6c. |

## Decisions for the orchestrator

1. Accept a neutral, deletion-free S3p6a (record on the node, four readers, barrier classes kept on the old answer), or fold it into S3p6b?
2. `short rec` in `AstNode` (no size growth).
3. Split into S3p6a1/S3p6a2, or one batch?
4. Do the barrier classes need their own S3p6 step before S3p6b?

# Phase 1 (implementation, worktree `s3p6a1`, branch `bind/s3p6a`, base `65b68aca`)

## Commits
- `25f7dd9e` Stamp each identifier with its S3p1 row and read it in four places (`AstNode::rec` in the tail padding, static size assert 216 B on LP64; producer `s3p1_ident_rec` in `p_primary` for `g_ast_arena`/`g_ast_init_arena` only, GEN pass, not narrowing, not incomplete; `s3p1_reader_local` for cap, szcnt, szfor, mir; `#itmpN` clones marked `AST_REC_CLONE` in `clone_inline_expr` and `mir_clone_inline_expr`, no clone map; `g_s3p1_replay` around the rejected-statement walk; `S3P1_ROWS_MAX` 32766 => `incomplete.rows`).
- `db793cde` Test that a function with too many S3p1 rows is incomplete and unchanged (`scripts/tests/test_s3p1.py` `RowOverflowTests`: 330 blocks x 100 block typedefs = 33000 rows, 0.1 s; asserts rc 0, `incomplete.rows=1`, no FAIL, output equal with and without verify; 326 blocks has no `incomplete.rows`).
- One zero-cost debug counter family through the existing `DCC_BIND_STATS` (`S3p6a.<site>.<class>`); no new env gate. Barrier classes are cached per row (`barrier_class` cache reset in `resolve`).

## Reader counters (CENSUS = tests + BLK1 + BLK2 fuzz programs, 3 hosts; total / programs)
| site | hit | none | barrier | scan1 | clone | unborn | other classes |
|---|---|---|---|---|---|---|---|
| cap | 422/19 | 3/2 | 1/1 | 343/13 | 49/3 | 0 | 0 |
| szcnt | 16/7 | 0 | 0 | 0 | 0 | 0 | 0 |
| szfor | 12843/699 | 1/1 | 14/11 | 0 | 0 | 0 | 0 |
| mir | 234/24 | 9/4 | 26/4 | 0 | 26/3 | 14/5 | 0 |
Never hit: rejected, narrow, incomplete, overflow (only in the overflow unit test: `szfor.overflow=1`), enum, redecl, stale, other. `rejected` stays 0 because replay nodes are scan-arena nodes that no gen-pass reader sees; the class is kept (counted) for S3p6b. `unborn` (mir only, 14) = a row with no live Sym (anonymous struct local etc.): old answer, named. Clone fallbacks are now class `clone` (exact by-name), no clone map. With `DCC_S3P1_VERIFY` every HIT/NONE answer is compared with `find_local`: 0 FAILs on the whole corpus, so no non-barrier disagreement exists for any of the four readers.

## Results (all at head `db793cde` unless marked)
- RG (pre-commit build, comment-only difference to head): 5679 files x 8 modes (`plain g gline stk nonarrow audit ver c`, `--leak-check`) identical, with `probe/S3p1/cr,cr2,cr3`, `probe/S3p3a/cr`, `probe/S3p6a/shapes`. At head: 5679 files x 4 modes (`plain ver4 ver g`) identical (`ver4` = `DCC_S3P4_VERIFY=1,DCC_S3P4_ABORT=1`).
- `prove.py` (run 1 + `--resume --keep-going` with `--extra shapes`): pre, gate full, rg 1011x5, rg-e1 (`DCC_BIND_AUDIT=1`) 1011x5, rg-x 8x5, perf (0 changed, 0 appended), deadcode 103 (limit 103), verify OK. The fuzz step "FAIL" is a tally artefact: prove adds the 51-program frontend line to BLK1/BLK2/FLT (ok 212 = 161 + 51 etc.). Fuzz tallies for the parent and for `s3p6a1` are the same: BLK1 ok 161 / limit-only 39, BLK2 ok 171 / limit-only 29, FLT ok 118 / INVALID 2, FRONT 34 (I ran the parent too to prove it).
- timesplit `--tests`: TIME PASS max 1.33 <= 3.0, total 1.008 <= 1.15.
- oraclesplit `--tests --extra shapes`: ORACLE PASS 825 files x 2 modes, no REGRESSION.
- sansplit `--tests --extra shapes`: SAN PASS 4076 compiles, no finding.
- `verify-batch.py check --deadcode`: VERIFY OK.
- unit test: `python3 -m unittest scripts.tests.test_s3p1` 14 tests OK.

## Overflow test notes
Blocks of `{ typedef int T0..T99; }` make rows with no code. A generated function of 33000 sequential `{ int a; }` blocks does NOT work as a test: the parent segfaults on it above ~10000 blocks and refuses 3000 ("too large to compile: 33029 MIR instructions"), and 33000 one-typedef blocks need 30 s (quadratic block handling, pre-existing). 100 typedefs per block avoids both.

## Residual / notes for the orchestrator
- Synthesized identifiers elsewhere (`dcc_ast_stmt_meta.c` ~124, `dcc_ast_support.c` ~2951-2968, `dcc_licm.c` ~500 and ~767) keep `rec 0`; they would fall in `other` (0 hits in the corpus). Not touched.
- Pre-existing: parent segfault on a function with ~10000+ blocks (stack depth?) and quadratic time on 33000 blocks; not logged as a gap (no valid-program need), mention only. `gaps/S3p6ax290.c` untouched.
- The barrier rows (41 hits in the census) keep the old answer; S3p6b/S3p7 material as in Phase 0b.
- Old worktrees `s3p6a`, `s3p6a-base` untouched; scratch (`.mac`, `.err`) removed; no stray processes; no remote scratch dirs left.
