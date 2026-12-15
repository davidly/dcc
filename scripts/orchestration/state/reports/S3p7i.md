# S3p7i report: flip prerequisites (bind-overlay view symbols, hidden-global ident, assign-destination guard) + block-scope regression tests

Branch `bind/S3p7i`, head `c3489e10` (one commit on `main` = `0d77ec67`), worktree `/home/dave/dcc-wt/s3p7i`.
Type: identity for the compiler change (output byte-identical on every existing file); the new tests add rows only.
Scratch/evidence: `~/dcc-plan/probe/S3p7i/` (`prove1.log`, `fuzz-cur.log`, `fuzz-par.log`, `oracle.log`, `san.log`, `time.log`, `rgc/`),
proof table `~/dcc-plan/reports/S3p7i-proof.md`, gap `~/dcc-plan/gaps/S3p7ix430.c`.

## What changed (compiler)

* `struct Sym::is_view` (`dcc.h`), set by `decl_fill_sym_view` (`dcc_declarator.c`): the bind-overlay view carries the type, shape and
  qualifiers but no frame slot (offset 0) and no `locals[]` entry. Nothing in this tree makes `n->sym` a view yet (the overlay is on only
  inside `ast_bind_begin..end`), so every guard below is dormant until KV2 and the output is unchanged.
* `mir_object_eligible` (`dcc_mir.c`) returns 0 for a view; `mir_get_object` does not count a view's `register` flag in
  `has_declared_register_object` (a view must not change a function-level flag the replayed real symbol sets later).
* F2 in `mir_ident_symbol`, hidden-global branch: returns `node->sym` when non-NULL and its name equals the identifier, else NULL;
  `A1.mir_ident_symbol_hidden` still counts the NULL answer (in this tree `node->sym` is always NULL on this branch, so it fires exactly as before).
* Assignment-destination guard (AST_ASSIGN of a struct from a call): `node->a->sym` only when not a view, else `find_sym`.
* Extra guards from the audit: `mir_inline_ident_symbol` (`dcc_mir_spilled_cfg.c`) returns NULL for a view (9 callers: the inline matchers read
  `storage`/`is_array` of globals); `mir_match_inline_postincrement_store` declines a view pointer (a view of a block `static`/`extern` has
  `storage == SC_GLOBAL/SC_EXTERN` with the source name, not the backing label).
* Doc: one paragraph in `docs/docs/en/appendix/00-architecture.md` ("One production body walk"). CHANGELOG: not touched (the last four
  compiler batches did not; it records user-visible changes only).
* Dead code: none removed, none orphaned (deadcode 103 = limit, unchanged). No `DCC_S7B*` knob, no `s3p1_ident_use/sym`, no kernel view.

## Guard audit (every direct view-Sym consumer examined)

A view reaches a consumer through (a) `n->sym` once the flip lands, (b) `mir_ident_symbol`'s fallback (`find_sym` first, then `node->sym`),
(c) `s3p1_reader_local`/`live_sym` (already view-aware: S3p6a), (d) `ast_bind_decl(id)->view` (bind audit only).

| Consumer | Reads | Verdict |
|---|---|---|
| `mir_get_object` / `mir_object_eligible` (only call sites: `mir_get_object`, and `locals[local]` in the probe-home repair, real syms) | storage, offset, type | **guarded** (`is_view` -> 0, no object, no offset taken) |
| `mir_get_object` register flag | `is_register` | **guarded** (`!is_view`) |
| `mir_ident_symbol` hidden branch (F2) and fallback | returns the Sym; every offset consumer goes through `mir_get_object` | safe by the eligibility guard |
| AST_ASSIGN struct = call (`mir_lower_aggregate_call_address(node->b, destination_symbol)`, offset of the destination) | offset | **guarded** (brief) |
| `mir_capture_struct_initializer(target)`, `mir_lower_aggregate_call_address` callers 2722/3293/5660 | offset | real syms / call temporaries (`call->sym`), never an ident |
| `mir.c:3127` compound literal `node->sym->offset` | offset | node kind is AST_COMPOUND_LITERAL (`#clit` local, real) |
| `mir.c` 3035/3214/3362/4791 (`array_symbol`, `symbol->is_array/elem_size/type`) | type/array shape | view carries them; this is the point of the view |
| `mir.c` 4447 `mir_va_plain_cursor` (storage SC_LOCAL/PARAM) -> `mir_get_object`/`mir_emit_ident_store` | storage | name-keyed MIR; object via eligibility |
| `mir.c` 1963 (`s3p1_reader_local` predicate), `dcc_ast_sizeof.c` 909/271, capture sites | type, storage SC_LOCAL/PARAM, flags | view-aware by design (S3p6a) |
| SC_FUNC readers: `dcc_ast_build.c` 985/1205, `dcc_ast_metadata.c` 102/109, `dcc_ast_sizeof.c` 489, `dcc_ast_support.c` 1456/1595/1757, `mir.c` 2663/2669/5579/5584 | `storage == SC_FUNC` | a view is never SC_FUNC |
| `dcc_ast_classify.c` 1237 (`is_array` -> `type_add_ptr(sym->type)`) | type | fine |
| `dcc_mir_spilled_cfg.c` `mir_inline_ident_symbol` (9 callers) and `mir_match_inline_postincrement_store` (`pointer->storage == SC_GLOBAL/EXTERN`) | storage/name of a global | **guarded**; unreachable today (inline callees are single-expression, `has_inline_local` excluded, no block locals) |
| `dcc_mir_machine_*` `mir_wide_hash_symbol`/`mir_flagged_hash_symbol` (`symbol->offset`) | offset | hash globals/callee syms of recognised inline callees only |
| `dcc_s3p4.c compare_symbol` | `sym_in(src->sym, globals)` | statistics/verify only, a view is not in `globals[]` |
| by-name `find_sym`/`find_local` readers (`dcc_array_narrow.c` 1181, `dcc_ast_support.c` 1378/2921/3201) | storage | overlay is visible to `find_local` only inside the bind window (`g_bind_overlay_on`) |
| `audit_symbol(&rec->view, ...)` (bind audit) | field-wise compare | is_view is not compared |

Open risk for KV2 (not changed here): `live_sym` can return `&locals[i]`, a real Sym whose slot is reused after the block exits
(`mir_pointer_array_root` already documents "parse-time local symbol slots are reused"); MIR re-resolves by name first (`find_sym`), so
`n->sym` is only the fallback after the name check. The flip batch should re-run the oracle with `DCC_BIND_AUDIT`-style checks on that path.

## Tests added (8.3, `tests/*.c`, `tests/baselines/*.txt` from clang ASan/UBSan, 7 appended perf rows)

Each prints hashes/counts of block-scope shapes next to function-scope twins (`same=1`), so a wrong width, stride or extension changes
the output: `tblkfcn` (narrow block local in compare, folded, comma, sizeof, float conversion contexts), `tcommbk` (comma and `++`/`--`/`+=`
on block locals, block pointer in a comma compare), `tvarshd2` (block local hiding a global / parameter / array / struct, variadic argument
promotion, struct assigned from a call into a hiding block struct), `tlocext2` (block-scope externs beside same-named locals, loops), `tfzblkp`
(block pointer stride/width: u32/s32 words, `Item **` table, `**pp` byte writes, `*q++`/`*++hq`, `Tri` stride, ptr diffs, byte/half views of words),
`tfzscp2` (`*(p + 3)` stride of block pointers/arrays that hide a global array or pointer, compound literals), `tppasg2` (K&R calls with struct
and narrow args, pointer stores through block `**pp`, struct assign through block locals).
Perf rows (peep, nopeep cycles; peep, nopeep size): tblkfcn 205880/207310/10496/10752, tcommbk 128176/132142/7296/7680, tfzblkp 220549/228220/10752/11648,
tfzscp2 143341/145445/7424/7680, tlocext2 95846/96966/5120/5632, tppasg2 135022/137026/7296/7552, tvarshd2 121221/124217/5504/5888. Inserted in sorted
position next to neighbours; `git diff` shows 7 added lines and no removed or changed line.

### Test x configuration table (chk.sh, peep; the oracle run also covers nopeep/nonarrow)

`flip ref` = `s3p7g-flip` (flip + USE + these fixes). `S7B=4` = flip ON, USE OFF (identifier field stays NULL, AST types true: the failing
configuration of the seven oracle failures); `S7B=1` = flip off, USE on; `S7B=5` = both off.
peep and nopeep were both run for parent / this tree / flip ref (all PASS); the S7B modes were run peep only.

| test | parent `s3p7g-base` | this tree | flip ref | flip ref S7B=4 (no USE) | S7B=1 / S7B=5 |
|---|---|---|---|---|---|
| tblkfcn | PASS | PASS | PASS | **FAIL** (`short`, `float` lines) | PASS / PASS |
| tcommbk | PASS | PASS | PASS | **FAIL** (`short` line) | PASS / PASS |
| tvarshd2 | PASS | PASS | PASS | **FAIL** (`shadow_short`) | PASS / PASS |
| tlocext2 | PASS | PASS | PASS | **FAIL** (loop/extern line) | PASS / PASS |
| tfzblkp | PASS | PASS | PASS | **FAIL** (words, table, steps, stride) | PASS / PASS |
| tfzscp2 | PASS | PASS | PASS | **FAIL** (union, half) | PASS / PASS |
| tppasg2 | PASS | PASS | PASS | **FAIL** (knr, pp) | PASS / PASS |

The existing tests behave the same way under S7B=4 (tblfcons, tcommapd, tfuzzblk, tfuzzcl3, tfuzzcl4, tppasgn, tfuzzscp FAIL; tvarshd and the
probes lx.c/tv.c pass), so the table reproduces the S3p7a failure set. First drafts of tcommbk/tvarshd2/tlocext2 (shapes copied from `tv.c`, `lx.c`,
`r3`) passed even at S7B=4; the shapes that actually fail there turned out to need a non-constant narrow initialiser inside a loop body, a hiding
parameter or an extern in a loop (`short b = (uint16_t)bytes[i] - 3; (1, b)`), and were added: all seven tests now have teeth against the flip.

**Fix-reverted measurement: not done** (the brief forbids a second flip tree; `DCC_S7B` has no knob for them). From the S3p7a table:
tfzscp2 depends on F2 (hidden-global branch) plus USE; tfzblkp/tfzscp2/tppasg2 depend on `is_view` once USE hands MIR the overlay view (without
the eligibility guard a view would become an object at offset 0); `tppasg2`/`tvarshd2` struct-from-call into a block struct exercise the
assignment-destination guard, which is only reachable if KV2 drops the struct skip of USE (the S3p7a prototype leaves struct idents' `n->sym`
NULL), so for that single guard the tests are **weak** (no configuration can fail them by reverting it today). Flag for KV2: with the struct
skip removed, run these two tests with the guard reverted before landing.

## Proof (head `c3489e10`)

* Gate: `c3489e10 full PASS clean 2026-12-12T12:03:13+11:00 mint` (`build/gate/history.txt`), 0 regressing perf rows, 7 appended.
* `rgsplit` (prove.py steps): tests corpus incl. the 7 new files, 1022 files x 5 modes identical; with `DCC_BIND_AUDIT=1` 1022 x 5 identical; extras
  (`S3p1/cr,cr2,cr3,cr4`, `S3p3a/cr`, `S3p6a/cr`, `S3p7c/mut`, `S3p7c/neg`, `S3p7d/gen`) 12676 files x 5 modes: 7 DIFF lines, all timeout noise, no
  LEAK: `S3p6a/cr/perf1/pg02000.c` stk/g mac/err/rc (compiles in ~33 s locally, rgsplit's 120 s timeout expires on loaded hosts) and
  `S3p6a/cr/mut1/m001684.c` plain err; compiled alone with both compilers (`-I.`, plain, `-g`, `-fstack-check`) the stderr, stdout, rc and `.mac`
  (after the version header) are identical (`probe/S3p7i/rgc/`). `prove.py` therefore recorded `PROOF FAIL` at step rg-x (4/9); the remaining steps were run by hand below.
  `prove.py --type identity` does not exist (`fix|refactor`); `--type refactor` was used.
* Oracle (`oraclesplit`, tests + the same extras, 13502 files, default,nonarrow,nopeep): **ORACLE PASS**, REGRESSION 0, DIFF-WRONG 0, MODEDIV 0, FIX 0
  (OK 5200/5201/5197, SAME-WRONG 2386/2385/2389, NOORACLE 5916).
* Sanitizer (`sansplit`, tests + `S3p7c/mut`, `neg`, `S3p7d/gen`, `S3p1/cr3`, `cr4`; 3936 files x 4 modes): 8 findings, one site, not touched by this batch:
  `expected_arg_type` `dcc_expr.c:1155` index 16 of `int[16]` (mutants a000443, a000908 with more than 16 parameters) = the known gap `gaps/S3p6acr302-expected-arg-type-oob.c`.
* Compile time (`timesplit --tests`, bee exclusively, 5 rounds): median 1.009, p90 1.097, total **1.008** (limit 1.05), max 1.325 on a tiny file (texbnd08.c) = noise; `TIME PASS`.
* Fuzz (`fuzzsplit`, BLK1 BLK2 FRONT) cur = parent: BLK1 200: ok 161, limit-only 38, INVALID 1 (+17 frontend ok); BLK2 200: ok 173, limit-only 27 (+17 frontend ok);
  FRONT 34 ok. The parent run (`S3p7i-par`) gave exactly the same lines. (`prove-parent-tallies.json` says BLK2 ok 171-172 / limit-only 28-29: stale for
  this parent; the parent run itself is the reference.)
* `verify-batch.py check --deadcode`: VERIFY OK (clean, descends, gate PASS, 7 perf rows appended, deadcode 103/103, no strays).

## Bugs found, not fixed

* `gaps/S3p7ix430.c` (wrong output): a `for` initialiser variable of a narrow type that shadows a file-scope scalar of another width
  (`int32_t gv` global, `for (int8_t gv = -2; gv < 3; gv++) step(h, gv)`) is read/stepped at the wrong width; clang `ffe35cc0`, dcc `00020000` (peep and
  nopeep, parent `0d77ec67`, this tree and the flip reference alike). Same class as `S3p4x266-forinit-global-type.c` (for-init variable shadowing a file-scope
  object of another type). The tests keep off this construct (the hidden global of `tvarshd2`'s for loop is a `uint16_t` shadowed by a `uint8_t`, which is correct).
* Pre-existing SAN site (known): see Proof, `S3p6acr302`.

## Files touched

`src/dcc/dcc.h`, `src/dcc/dcc_declarator.c`, `src/dcc/dcc_mir.c`, `src/dcc/dcc_mir_spilled_cfg.c`, `docs/docs/en/appendix/00-architecture.md`,
`tests/perf_baselines.csv` (7 added rows), 7 x `tests/<name>.c` + `tests/baselines/<name>.txt`.

## Rule slips and open issues

* Ran `chk.sh` once directly in `probe/S3p7a/` (its `w-*` dirs removed again) to try the old `lx.c`/`tv.c`; small local `chk.sh` loops (7 tests x 3 trees x 2 modes, at most 56 runs) and a
  two-file local comparison of the rg false-DIFF files, no corpus loop. Test files were authored in `tests/` and `chk.sh` work dirs `tests/w-*` removed after each run.
* The gap file name `S3p7ix430` is 9 characters (like the other gap files), so `chk.sh` needs a short copy (`probe/S3p7i/g430.c`) to run it.
* KV2 must (1) re-run these seven tests and `tfuzzscp`/`tfuzzclo` on the flip, (2) remove the struct skip only together with an assignment-guard check, (3) watch
  the stale `&locals[i]` fallback in `mir_ident_symbol`.
