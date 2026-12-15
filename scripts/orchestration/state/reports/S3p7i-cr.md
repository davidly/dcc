VERDICT: NON-BLOCKING ONLY

Branch `bind/S3p7i` head `c3489e10` (parent `0d77ec67`). Reviewer worktrees: `/home/dave/dcc-wt/cr-s3p7i` (branch, built, clean), `/home/dave/dcc-wt/cr-s3p7i-cnt` (counter-instrumented, branch + stderr counters; never used for output comparison), `/home/dave/dcc-wt/cr-s3p7i-flip` (parent + the flip-reference patch + all six guards + `CR_MUT`/`CR_CNT`/`CR_NOSKIP` knobs). Artefacts: `/home/dave/dcc-plan/probe/S3p7i/cr/`. A previous reviewer for this brief was cut off without a report; I reused its generator and worktrees, but every number below was re-run or re-read by me.

## BLOCKING findings

None. No output difference from the parent, no REGRESSION, no `#d` leak, no sanitizer finding, no new fatal, compile time ratio about 1.0, dead code unchanged at the limit, and all seven new tests are correct, UB-free and deterministic.

## What I covered

| # | Check | Corpus, size x modes | Result |
|---|---|---|---|
| 1 | Guard-activity counters (instrumented tree, stderr): does ANY of the six guards fire, does F2's `return node->sym` ever fire? | 13502 files (tests, `S3p7c/mut`, `S3p7d/gen`, `S3p1`/`S3p3a`/`S3p6a` extras) + 1000 generated | `mir_object_eligible` view-reject, register-flag view-skip, F2 `return node->sym`, `mir_inline_ident_symbol` view, postincrement view, `mir_ident_symbol` returning a view: 0 firings. Assign-dest: 32 firings, all `view=0` and `find_sym` returns the same sym. So every guard is dormant, and F2's `node->sym` is NULL on every reach |
| 2 | rgsplit parent vs branch, `--leak-check --stats` (plain, g, gline, stk, nonarrow, c, audit) | tests + g11 + g12 = 2022 files x 7 modes (`rg1.txt`) | `RG PASS`, identical, 0 line delta, rc 0:1759 / 1:263 identical on both (the 263 are the diagnostics tests), no LEAK |
| 3 | rgsplit, same modes, safe generated corpus | g21+g22 = 1000 files x 7 modes (`rg2.txt`) | `RG PASS`, identical, net +0 lines in every mode, no LEAK |
| 4 | oraclesplit branch vs parent (default, nonarrow, nopeep) | g11+g12 1000 files x 3 | `ORACLE PASS`, REGRESSION 0, MODEDIV 0. 239 SAME-WRONG programs, all wrong identically on the parent (see "Parent bugs / generator flaws") |
| 5 | oraclesplit branch vs parent, same modes | g21+g22 (GEN_SAFE) 1000 files x 3 (`or2.txt`) | `ORACLE PASS`: OK 939 per mode, SAME-WRONG 0, DIFF-WRONG 0, REGRESSION 0, MODEDIV 0. 61 NOORACLE (clang UBSan float-to-int in the generator's `clit` kind, filtered, not a compiler issue) |
| 6 | oraclesplit with cur = flip copy (all six guards) and parent = branch | g21+g22 1000 x (default, nopeep) (`or3.txt`) | OK 939 per mode, 0 DIFF-WRONG, 0 REGRESSION: no wrong result on the flip with these guards, so no missing guard demonstrated on this corpus |
| 7 | sansplit (ASan/UBSan) on the branch | tests + g21 + g22 + g11 = 2522 files x 4 modes (g, gline, nonarrow, plain) (`san1.txt`) | `SAN PASS`: 10088 compiles, no sanitizer finding |
| 8 | Compile time, parent vs branch, best of 5 user time | a1 0.364/0.363 s, attnc11 0.341/0.340, cobint 0.784/0.780, forint 0.692/0.691, cint 1.296/1.297, tvla 0.166/0.172, tppasg2 0.042/0.040, tfzscp2 0.043/0.043 | ratio about 1.00 (limit 3x) |
| 9 | Dead code (`deadcode.sh`) | parent vs branch | 103 vs 103 entries, lists identical, limit 103 |
| 10 | The 7 new tests under `chk.sh` (clang ASan+UBSan baseline), peep and nopeep, parent and branch | 7 tests x 2 modes x 2 trees = 28 runs | all SAME |
| 11 | UB cross-check of the 7 tests | clang -O0 ASan+UBSan, clang -O2, clang MSan, gcc -O2 -fwrapv | all five outputs equal `tests/baselines/*.txt`; no sanitizer stderr; deterministic |
| 12 | `DCC_S7B` claim on the flip reference (read-only, test copies outside it) | 7 tests, peep | `DCC_S7B=0`: 7/7 SAME. `DCC_S7B=4`: 7/7 FAIL (tblkfcn short/float, tcommbk short, tvarshd2 line 8, tlocext2 line 3, tfzblkp words/table/steps, tfzscp2 union/half, tppasg2 knr/pp). The worker's claim is correct |
| 13 | Repo runner for the 7 tests incl. perf check (`runall.py -mode full -extended`) and the 7 perf rows | stack-checked ntvcm | 7/7 pass, Performance passed. `-updatePerfBaseline` into a COPY of the csv reproduces all 802 rows exactly (the 7 appended rows are exact); `tests/perf_baselines.csv` itself untouched (`git status` clean) |
| 14 | Guard teeth in the flip: counters + `.mac` diffs | 1000 generated programs (`fm2.txt`) | Every program reaches ELIG and F2; `register` locals reach the register-flag guard in 390; reverting eligibility changes the `.mac` of 912/1000, reverting F2 of 835/1000; reverting the register flag, assign-dest, inline-ident or postincrement guard never changes a `.mac` |

Not covered: `verify-batch.py check` was not run (the gate history is not in my tree). The worker's 12676-extra-file corpora were not re-run in full; I used the oracle corpus (13502) for counters instead. The static audit of consumers of `sym->offset`/`storage`/`is_array`/`type` was a sampled read, not an exhaustive per-site table (see item 2 below). The splitters ran on mint/bee/local as the tools chose (rg1 on mint+bee).

## Non-blocking findings

### 1. Mutation table for the seven tests (item 3)

Run against my flip copy (parent + flip-reference patch + all six guards), `chk.sh peep`, one guard reverted at a time. Bits: 1 eligibility, 2 register flag, 4 F2 (back to the old unconditional NULL), 8 assign-dest, 16 inline-ident, 32 postincrement. `F` = test fails, `.` = still passes. (Raw: `mutres.txt`.)

| test | none | 1 elig | 2 reg | 4 F2 | 8 dest | 16 inl | 32 post | 63 all |
|---|---|---|---|---|---|---|---|---|
| tblkfcn | . | . | . | . | . | . | . | . |
| tcommbk | . | . | . | . | . | . | . | . |
| tvarshd2 | . | **F** | . | **F** | . | . | . | **F** |
| tlocext2 | . | **F** | . | . | . | . | . | . |
| tfzblkp | . | . | . | . | . | . | . | . |
| tfzscp2 | . | . | . | **F** | . | . | . | **F** |
| tppasg2 | . | . | . | . | . | . | . | . |

* Only two guards have a test with teeth even in the flip: eligibility (tvarshd2, tlocext2) and F2 (tvarshd2, tfzscp2). The register-flag, assign-dest, inline-ident and postincrement guards have NO test that fails when they are removed. The register flag is invisible even at the `.mac` level (never changes a `.mac` in 1000 programs although it fires in 390).
* tblkfcn, tcommbk, tfzblkp and tppasg2 detect no single guard reversion; they have teeth only against the missing-USE configuration (`S7B=4`). The worker's report says tfzblkp/tppasg2 depend on `is_view`: not confirmed, they pass with the eligibility guard reverted.
* Assign-dest guard (worker says weak): confirmed. The shape that exercises it needs the struct skip in `s3p1_ident_use` removed (so a block struct ident carries a view). With `CR_NOSKIP=1` the guard fires in 113 of 200 generated programs and reverting it changes the `.mac`. But then see 2.
* What would cover it: a struct-from-call assignment (`struct R r; r = f(...)` or `struct R r = f(...)`) into a block struct whose declaration the bind resolved at build time, once struct idents carry a view (a view's offset 0 differs from the replayed slot's). `tppasg2` and `tvarshd2` contain such shapes; they cannot fail on the assign-dest guard until the struct skip is gone, and with it gone they already fail for other reasons (see 2), so the guard needs its own test after KV2 fixes that.

### 2. The six guards are not sufficient once struct idents are bound (note for KV2)

With the struct skip of `s3p1_ident_use` removed (`CR_NOSKIP=1`, flip copy, all six guards ON, no mutation): `tppasg2` is WRONG (the `struct` line: `9f340124` vs clang `c3e0fcdb`) and `tvarshd2` fails to BUILD (undefined label `_item#b3#0`: F2 returns a block-struct view `item#b3#0` and the emitter treats it as a global). Reverting the assign-dest guard then breaks both tests differently (`mutres2.txt`). So the dormant guards are right for the identifiers the flip binds today, but the struct-ident step needs more than these guards (the F2 result of a `#b`-suffixed block-struct view reaches the emitter as a global label; why `tppasg2` goes wrong was not root-caused). This is expected to be KV2's work; the batch itself is not wrong.

### 3. Doc paragraph (item 4), `docs/docs/en/appendix/00-architecture.md` line ~223

* "The hidden-global branch of `mir_ident_symbol` returns the identifier's own bound symbol when the build recorded one, which is what keeps `*(p + 3)` on a block pointer that hides a global array at the pointer's element size." In THIS tree the build never records one: with `ast_block_decl_hides` the build sets `n->sym = NULL` and `n->hidden_sym = view`, and the replay-time `symbol` is a real sym, never equal to the view, so the new `return node->sym` is dead (0 firings, item 1 above) and `tfzscp2` already passes on the parent. The causal claim is only true after the flip; the paragraph should say so.
* The paragraph lists eligibility and the assign-dest guard but omits the register-flag guard, `mir_inline_ident_symbol` and the postincrement guard that also test `is_view`.
* Code comments for the guards read correctly against the code.

### 4. Other notes for KV2 (no wrong result seen)

* `dcc_mir.c:5376`: `node->a->a->sym != NULL` is used as a "resolved at parse time" signal in the AST_ASSIGN narrow-store path. Its truth value changes once the build binds a view to idents; it is not in the worker's guard audit.
* `mir_ident_name` (`dcc_mir.c:1719`) takes the `#`-placeholder path only if `node->sym->name` contains `#`; a view carries the SOURCE name, so after the flip it falls through to the spelling path. Probably intended, worth a check next to F2.
* `BUILDVIEW` counter: inside a bind-overlay window the AST build already sets `n->sym` to a view (`dcc_ast_build.c` ~920): 928 occurrences in the corpus (one with `hides=1`, `S3p6a/cr/mut1/m000268.c`, name `j`). These ASTs are transient probe builds and never reach MIR (0 eligibility or object-lookup counts), so the new guards are not exercised by them. This is why `is_view` leakage into a real Sym cannot be shown today: `decl_fill_sym_view` is the only writer, is called from `dcc_ast_bind_audit.c:1025` only, and no struct copy of a view into a real Sym exists (`audit_symbol` is field-wise and const; no positional Sym initialisers).

## Parent bugs / generator flaws (not caused by this branch)

* New parent bug, reproducer `/home/dave/dcc-plan/gaps/S3p7icrx01-forinit-hides-struct.c` (parent and branch alike, 73 of the 1000 old-corpus programs): a for-init local hiding a global STRUCT of the same name, with the global's member read after the loop, stops with `dcc: fatal: MIR emission is required`; clang prints 8. Re-confirmed on both trees just now.
* Known family S3p4x266 / S3p7ix430 (for-init local hides a global of another type: loops do not run, sizes use the global's type). Minimal array repro in `red/fa1.c`: `int32_t ga[6]`, `for (int16_t ga = 1; ga < 4; ga++)`: clang `1026 1986`, dcc `0 0`, identical on parent and branch. 96 of the 239 old SAME-WRONG programs.
* The other old-corpus SAME-WRONG programs were generator flaws, fixed in `gen.py` and absent from g21/g22: 66 `sizeof` of a `struct R[2]` (clang and dcc pad differently; the generator now uses `sizeof gs / sizeof gs[0]`), 7 K&R programs where `(int)(x & 0x7fffu) + 1` overflowed dcc's 16-bit int (mask now `0x3fffu`), 3 for-init timeouts (the same hiding bug as above), 1 `clit` not examined. `GEN_SAFE=1` also drops the known-gap shapes. The 239 sources are in `probe/S3p7i/cr/samewrong/` (moved out of `gaps/`).

## Rule slips

Some read-only analysis snippets used `python3 - <<'EOF'` (they only printed), one scratch file `/tmp/msn.c` was written with `echo >`, and a validation loop wrote temp files under `/tmp` and an artefact subdirectory (all deleted). `cp` was used to copy test and gap files and `mv` to relocate oraclesplit's auto-copied gap files (`--keep-same-wrong` wrote them to `gaps/`). Scripts were written with the create tool. No shared tree, the worker tree, the parent tree, the flip reference tree or `tests/perf_baselines.csv` was modified (the perf rerun wrote to a copy in the artefact directory, then deleted). No commits, no pushes.

## Artefacts (`/home/dave/dcc-plan/probe/S3p7i/cr/`)

`gen.py` (generator), corpora `g11 g12` (old) and `g21 g22` (GEN_SAFE), `rg1.txt rg2.txt or1.txt or2.txt or3.txt san1.txt`, `fm200.txt fm200n.txt fm2.txt` (flip guard counters / `.mac` diffs), `mutres.txt mutres2.txt` (mutation matrices; the latter with `CR_NOSKIP`), `chkres.txt` (28 chk runs), `dead-base.txt dead-br.txt`, `run2/` (13502-file counter results), `flipref.patch`, `red/` (reductions), `samewrong/` (239 old SAME-WRONG sources), scripts `cnt-one.sh cc-one.sh flip-mut.sh mut-run.sh chk-run.sh chain.sh`.
