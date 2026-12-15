# dcc: bind every name, type and constant when the AST node is built

Execution plan for the AST-binding series, written for sessions with a 200k-token context that run the
batches one at a time. Progress is tracked outside the repository, in `$DCC_ORCH_HOME/progress.md`.

Contents: 0 orientation and gates, 1 how binding works today, 2 inventory,
3 target design, 4 batches (each readable on its own), 5 dependencies and
worktree schedule, Appendix A probe matrix (the gap ids G* used by the batches
are defined there).

---------------------------------------------------------------------------
## 0. Orientation (read this before any batch)

### 0.1 Baseline and drift warnings

* Repository davidly/dcc. Find commits by subject (`git log --grep`), not by hash. The probe results in Appendix A
  come from frozen builds taken during the analysis; tables A.2/A.3 and batch B8 show the state of the struct-value
  family. Re-run the repros of a batch on the live tree before starting it.
* Other people edit this tree concurrently. Unrelated modified files (`.vscode/settings.json`, `.github/copilot/`)
  are not ours: never stage or commit them (use explicit `git add <paths>`, never `git add -A`) and do not reformat
  or revert others' hunks. The dcc-project skill's "Bind at AST build, never defer" section still tells authors to
  mark unresolved nodes with `deferred_types` / `hidden_sym` so the gate declines them. This plan deletes those
  markers (S3); S8 must rewrite that section.
* Line numbers below are approximate (they drifted by ~70 lines during the
  analysis). Use the function names; re-find lines with grep.
* Work only from a clean checkpoint. Each batch = one branch/worktree = one
  commit series; commit trailer `Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>`.

### 0.2 Hard constraints (from the task owner)

1. Bind during the AST build. Add no new deferral, repair or guess-and-fix
   logic. (Temporary instrumentation in B0 and scaffolding explicitly marked
   "scaffold" are the only exceptions and are deleted by S8.)
2. Zero tolerance: no unit-test regression and no perf-baseline regression
   (cycles and 128-byte-quantised COM size, peep and nopeep). Never move a
   baseline to hide a regression. Existing rows change only if the workload of
   that test intentionally changed; new apps add rows.
3. Do not test against older compiler builds and do not date bugs by
   bisecting; every bug found is treated as long-standing.
4. Never run the full fuzz range. Per command: at most 200 integer seeds,
   34 frontend seeds, 120 float seeds, using the windows in 0.5.
5. `.vscode/settings.json` is never committed.
6. Clean up `/tmp/probe`, `tests/w-*` and any `w-*`/`s-*` harness directories
   when a session ends.
7. Preserve debug metadata (`-g`, `-gline`) and peep/nopeep parity (dcc-project
   skill: every dcc change must review debug symbols/source debugging).

### 0.3 Probe harness (used by every batch to confirm a gap before and after)

`dccmake` rejects input names that are not CP/M 8.3 (`name` at most 8 chars,
`.c`). `chk.sh` is in the ignored `build/oracle-fix/` directory; if it is
missing recreate it (12 lines):

```sh
#!/bin/sh
# usage: chk.sh file.c [peep|nopeep]; exit 0 same, 1 differ, 2 other failure
f=$(readlink -f $1); p=${2:-nopeep}; d=$(dirname $f)/w-$(basename $f .c)-$p
rm -rf $d; mkdir -p $d
clang -std=gnu99 -Wno-everything -Werror=return-type -Werror=implicit-function-declaration -Werror=uninitialized -Werror=sometimes-uninitialized -Werror=format -Werror=int-conversion -Werror=incompatible-pointer-types -Werror=implicit-int -fsigned-char -fno-common -ffp-contract=off -fsanitize=address,undefined -fno-sanitize-recover=all -fno-pie -no-pie $f -o $d/host > $d/clang.log 2>&1 || { echo CLANGFAIL; head -3 $d/clang.log; exit 2; }
$d/host > $d/expected 2>$d/host.err || { echo HOSTFAIL; exit 2; }
cd <repo-or-worktree> dcc-input=$f dcc-output=T dcc-build-dir=$d/b dcc-peep=$( [ $p = peep ] && echo true || echo false ) dcc-stack-check=false dcc-stack-bytes=${STK:-4096} dcc-floatio=true dcc-flongio=true ntvcm-tool=ntvcm > $d/log 2>&1 || { echo BUILDFAIL; grep -i error $d/log | head -3; exit 2; }
(cd $d/b && timeout 20 ntvcm -s:0 T.COM | tr -d '\r' > ../actual)
diff $d/expected $d/actual && { echo SAME; exit 0; }
exit 1
```

Notes: a probe must print its result (a nonzero exit gives HOSTFAIL); link
failures show as plain BUILDFAIL (grep the log for `undefined symbol`; the
linker truncates symbols to 6 chars: `_VA_CO` = `_VA_COPY`, `___VA_` =
`__va_start`); `DCC_AST_REPORT=1` names the declined statement kind but prints
nothing for `MIR emission is required`; use `DCC_MIR_COVERAGE=1` (opaque
kinds) or `DCC_MIR_REQUIRE_COMPLETE=1 DCC_MIR_REQUIRE_EMIT=1` (strict) for
those. Probes use `int32_t/int16_t/int8_t`, no padded structs, no pointer
printing, `(int32_t)77` for variadic literals, `printf("%ld", (long)x)`.
To test a build other than the repo root (for example a worktree), change the
`cd` line. Running two worktrees at once needs separate `w-*` parents.

### 0.4 Standard gate SG (every batch runs this before its commit)

```sh
python3 scripts/build-dcc.py                       # canonical build (also builds debug host)
cmake -S src/dcc -B build/cmake-dcc -DCMAKE_BUILD_TYPE=Release && cmake --build build/cmake-dcc --parallel   # only if files were added
python3 -m unittest discover -s scripts/tests -p 'test_*.py'
python3 scripts/run-diagnostics.py --jobs 8
python3 scripts/run-known-bugs.py                  # `fails` count drops by exactly the repros the batch fixes; zero unexpected FIXED
DCC_MIR_REQUIRE_COMPLETE=1 DCC_MIR_REQUIRE_EMIT=1 python3 scripts/runall.py --mode full --extended --timeout 30 --failures-only
DCC_MIR_REQUIRE_COMPLETE=1 DCC_MIR_REQUIRE_EMIT=1 python3 scripts/runall.py --mode full --extended --no-stack-check --timeout 30 --failures-only
git diff --check
```

`runall` already fails on any cycle or COM-size regression against
`tests/perf_baselines.csv`. Added when the batch touches `dcc_mir*.c` or
exact schedules: the MIR host tests
(`cmake -S src/dcc -B build/mir-tests -DDCC_BUILD_MIR_TESTS=ON && cmake --build build/mir-tests --target mir-verify-test --parallel && ctest --test-dir build/mir-tests --output-on-failure`)
and the ASan/UBSan compiler build from the dcc-project skill when CFG, liveness,
ownership or recursion code changes. Debug metadata gate when frame layout,
scopes, statement boundaries or symbols can change:
`python3 scripts/runall.py --apps <focus apps> --mode full` plus the
debug-host ctest from the dcc-project skill.

Refactor gate RG (batches marked "no output change": B0, S1, S2.1, S3a): build the
parent compiler once (`cp dcc build/dcc-parent` on the parent commit) and prove
raw `.MAC` identical for every `tests/*.c` in peep and nopeep and with
`-g`/`-gline` (`scripts/mir-current-vs-parent.py --parent-compiler build/dcc-parent`
for the generated-candidate comparison, plus a `diff -r` of `./dcc ... -o` output
over the corpus; `tstdc` may differ only in `__TIME__`).

### 0.5 Fuzz windows (all "limited", clang-oracle, production configs)

```sh
BLK1=53964-54003,58652-58691,66436-66475,67047-67086,69961-70000   # 200 seeds: windows around seeds 53984,58672,66456,67067,69981 (block-local typing fixes)
BLK2=11460-11499,17444-17483,19000-19039,20200-20239,26400-26439   # 200 seeds: windows around block-pointer fixes (11480,17464,19020,20224,26421)
FLT=9408-9447,11294-11333,14552-14591                              # 120 float seeds around 9428,11314,14572
python3 scripts/clang-oracle-fuzz.py --seeds $BLK1 --configs production --off known --timeout 6 --jobs 6
python3 scripts/clang-oracle-fuzz.py --gen frontend --seeds 1-34 --configs production --jobs 6
python3 scripts/clang-oracle-fuzz.py --gen float --seeds $FLT --configs production --jobs 6
```

Use a separate `--work build/fuzz-<batch>` per run. A failing seed is reduced
(`--reduce N --config nopeep`) and triaged per
`.github/skills/dcc-fuzz-testing/references/clang-oracle.md`; a seed alone is
not a reproducer (record the full command). Two consecutive clean windows after
the last compiler change are the stop rule. Each batch below names which
windows it needs.

### 0.6 Conventions for tests and bookkeeping

* New regression test: `tests/tNAME.c` (name at most 8 chars), expected stdout
  `tests/baselines/tNAME.txt` produced by clang under ASan/UBSan (the harness
  `expected` file), a row in `tests/perf_baselines.csv` for the new app only.
  Never point `--update-perf-baseline` at the checked CSV: copy it to a scratch file, run
  `python3 scripts/runall.py --apps tNAME --mode full --update-perf-baseline --perf-baseline-file <scratch copy>`,
  then add the new app's row to `tests/perf_baselines.csv` by hand (quoted fields:
  `"app","peep_cycles","nopeep_cycles","peep_size","nopeep_size"`), next to its neighbours.
  The file is not strictly sorted (`tstrval` precedes `tstrconv`, `tvastruc` precedes `tvariad`), so
  do not re-sort it. `git diff tests/perf_baselines.csv` must show only added rows. If an
  existing row's cycles or size would change, that is a regression: stop and fix the cause.
  Diagnostics tests: `tests/diagnostics/NAME.c` + `tests/diagnostics/baselines/NAME.txt`
  (`DCC-EXPECT-ERROR:` header where used; see existing files).
* Each batch parks the repros of the gaps it covers as `tests/known-bugs/bugNNN.c` with
  `baselines/bugNNN.txt` (README there; next number after the highest existing one) before
  it starts, so `run-known-bugs.py` shows them failing. The batch promotes the repros it
  fixes to `tests/tNAME.c` (plus perf row), removes the parked copy, and adds a
  row to the "Clang-oracle regressions" table of `compiler-bugs.md` in the
  style `| <how found> | <what is bound/lowered now> | [tNAME.c](tests/tNAME.c) |`.
  Draft rows are given per batch below.
* Doxygen headers: update `@par Boundary` of every touched module; keep the AST
  module map in `dcc_ast.h`, the MIR map in `dcc_mir_internal.h`, the source map
  in `.github/skills/dcc-project/SKILL.md` and `src/dcc/README.md` current.
  New modules also go in `src/dcc/CMakeLists.txt`.

---------------------------------------------------------------------------
## 1. How binding works today (verified by reading the code)

1. `process_compound` (dcc_stmt.c) walks the function body. Top-level
   declarations are parsed in order with the real symbol table
   (`parse_local_decl_after_type`, dcc_decl.c): those names are bound when the
   next statement is built. Every other statement goes through
   `ast_process_statement` (dcc_ast_stmt_meta.c): build (`ast_build_stmt`),
   gate (`ast_stmt_supported`), lower (`mir_capture_stmt`), then the metadata
   walk (`ast_process_stmt_metadata`, dcc_ast_metadata.c) which replays the
   declarations.
2. Inside a nested block, a declaration is captured as an `AST_DECL` node
   holding a lexer-span snapshot (`struct DeclSpan`, dcc_ast_build.c). The
   builder registers only a token-level `DeclBinding` (name and a shallow
   `is_array` bit) in `ast_block_decls[]`; tags, typedefs and enumerators are
   bound at build (`ast_decl_span_bind_tags`, `enter_tag_scope`; commits "Bind
   nested-block tags while the AST is built" and "Scope struct/union tags defined in a
   for-init to the for statement"), objects are not. For-init declarations are not even in
   `ast_block_decls[]`.
3. So an identifier that names a nested-block (or for-init) object is built
   with no symbol: `AstNode.sym` is NULL (or the outer same-named symbol is kept
   in `hidden_sym`), its type defaults to int (`ast_expr_type_for_sizeof`),
   binary/conditional nodes get `deferred_types`, subscripts are reordered by
   `ast_integer_by_form` guesses, member names fall back to
   `ast_unique_field_by_name`, calls through such objects default to int.
4. `mir_capture_stmt` lowers the whole statement with those guesses and emits a
   `MIR_DECL_PLACEHOLDER` per `AST_DECL`. The metadata walk then replays each
   declaration (`mir_begin_declaration` / `ast_replay_decl_span` /
   `mir_end_declaration`): symbols and frame slots appear, the initializer is
   re-parsed from tokens and its MIR spliced at the placeholder, `#bN#k` /
   for-init / static renames are assigned (`enter_block_decl_rename`,
   `enter_for_decl_rename`, `enter_static_local_rename`).
5. At function end `mir_resolve_deferred_metadata` (~1180 lines, dcc_mir.c)
   repairs the guesses by name/instruction-range (alias rewrite, retyping,
   member resolution, subscript strides, conversions, pointer differences,
   inc/dec, sizeof). Unrepairable shapes become `MIR_OPAQUE` and then
   `MIR emission is required`.
6. The gate (`ast_stmt_supported`, dcc_ast_stmt_classify.c) decides support by
   speculatively replaying the declarations of a block or for-init (flag
   `scan_mode`, then rolling back counters and neutralising the probe's MIR with
   `mir_neutralize_decl_probe_since`). The statement is built a second time in
   the frame-sizing scan pass (`ast_scan_for_stmt`, `scan_function_body`).
7. Declaration decisions live in three hand-synchronised parsers
   (`parse_local_decl_after_type` dcc_decl.c, `scan_local_decl_after_type` and
   `scan_static_local_decl_after_type` dcc_func.c) plus name-keyed lexical
   pre-scans that change a symbol's type (`try_narrow_*`, `try_const_fold_local`,
   `local_name_used_ahead`, `g_ident_counts`).

Frame offsets are monotonic (`local_size`), two passes (scan, generate) must
assign identical offsets, and perf baselines are zero-tolerance, so any design
must keep allocation order identical (see S2).

---------------------------------------------------------------------------
## 2. Inventory of guesses, repairs, probes, gate mismatches and declines

Columns: where (function; `~NNNN` approximate line in dcc_mir.c or the named
file) | what is guessed | what repairs it | what depends on it | can it be bound at
build? (blocker) | dead when fixed (batch). Ids are used by the batches.

### 2.1 AST build side (A)

| Id | Where | Guessed | Repaired by | Depends on it | Bindable at build / blocker | Dead when fixed |
|---|---|---|---|---|---|---|
| A1 | `ast_build_primary` TOK_ID (dcc_ast_build.c ~810) sets `AstNode.hidden_sym`; `ast_ident_symbol` ~124; MIR `mir_ident_name`/`mir_ident_symbol` ~1349-1370, ~2360 | an identifier hidden by a pending block declaration has no symbol; the outer symbol is remembered only to be ignored | MIR rebinding by source spelling + alias rewrite (M1) | every shadowing of a global, param, outer local, static or for-init by a nested local | yes, once the block object is bound at the declaration (S2); blocker: no object record exists at build | `hidden_sym`, `ast_ident_symbol` hiding branch, MIR hidden_sym branches (S3, S4) |
| A2 | `ast_expr_base_ident_unresolved` ~419, `ast_types_deferred` ~1240, `deferred_types` set in `p_binary` ~1303 and the `?:` builder ~1343; consumed dcc_mir.c ~2922, ~2937, ~4341, ~4424, ~4564 | type of any expression rooted at a pending local is int | M6 (scoped-type repair, conditional-phi repair, widening) | arithmetic, comparisons, `?:`, comma, unary on nested-block locals | yes (S2/S3) | `AstNode.deferred_types`, `ast_types_deferred`, `ast_expr_base_ident_unresolved` (S3) |
| A3 | `ast_block_decls[AST_BLOCK_DECL_MAX=256]`, `ast_block_decl_binding/hides/is_array` (~2371-2461); `DeclBinding` = name + `is_array` from a token scan (`ast_build_decl_span` ~2014) | name list only; array-ness from `[` after the identifier at depth 0 (wrong for `T (*p)[N]`, `T (*f[2])(..)`); beyond 256 pending spans later names are silently not recorded | none | A1, A2, A4, A10 | yes; replace by bound declarators (S2) | the whole table, `AST_BLOCK_DECL_MAX` (S3) |
| A4 | `ast_integer_by_form`, `ast_lvalue_subscript_reversible`, `ast_reverse_subscript` (~888-960; callers ~1012, ~1081, ~1142, ~1379) | which operand of `x[y]` is the array when one side is a pending local | none (a wrong order is never fixed); lvalue `i[a] = v` is declined (probe f22) | `i[a]`, `1[array]`, stores through reversed subscripts | yes: bound types make the order decision exact | the three functions (S3) |
| A5 | `ast_expr_type_for_sizeof` (~172-180, int default for an unresolved ident), `sz_deferred_ident_type` and the `ast_types_deferred` branches (dcc_ast_sizeof.c ~107, ~292, ~346, ~588), `ast_sizeof_expr_value` | `sizeof` and promotion of an operand that is a pending local; only a token-recognised "simple scalar" declaration is trusted | `mir_register_deferred_sizeof` / `mir_resolve_deferred_sizeof` (M3) | `sizeof x`, `sizeof(x + y)` with pending locals | yes (S3) | `sz_deferred_ident_type`, `DeclSpan.simple_type/simple_name` (S3) |
| A6 | `ast_expr_is_pointer_assignment_rhs` ~470-520 | "unresolved => assume pointer-compatible" so an integer-to-pointer diagnostic is not raised | later diagnostics (E0920 can be missed or misplaced) | `p = local_ptr + 1` with pending `local_ptr` | yes (S3) | the two `ast_expr_base_ident_unresolved` branches (S3) |
| A7 | `peek_simple_unary_type` (dcc_expr.c ~978-1055), `AstNode.peek_type` / `operand_type` in `p_binary` ~1277-1295 | token-lookahead prediction of the right operand type (int for unknown identifiers) | `p_binary` builds the real rhs but the peek still steers common-type selection | binary expressions with a pending local on the right | yes: the real rhs AST carries a bound type (S3). Mark UNVERIFIED: audit every reader of `peek_type` first (B0 counter) | `peek_*` (S3 if the counter is zero) |
| A8 | `DeclSpan.simple_type`, `counter_name/counter_init`, `simple_name` (~1907-1915; readers `ast_decl_span_simple_type`, `ast_decl_span_int_counter`) | declared type recognised from a token pattern | replay parses it again | `sizeof` of simple pending scalars; counter-loop optimisations | yes (S3) | the recognisers (S3), unless the counter optimisation still needs the pattern: then derive it from the bound declarator |
| A9 | `ast_validate_stmt_symbols` / `ast_stmt_decl_touches_name` (dcc_ast_metadata.c ~230-250; `ast_decl_span_touches_name`) | any name "touched" by a declaration of the statement counts as declared | replay and the gate | undeclared-identifier diagnostics for statements containing declarations; today they surface as generic `DCC-E1002 unsupported AST statement` (probe und1: `{ {zz = 5;} { int zz = 2; } }`) | yes (S3: unresolved identifier at build is a precise E0201/E0920) | the exemption, `DeclSpan.touched/declared` arrays (S3) |
| A10 | `ast_block_enum_value`, `ast_block_enum_floor`, `ast_block_enum_decl_depth[]`, `ast_decl_span_declares_name` (~2380-2440), for-init floor (`ast_build_for_stmt`) | whether a later block declaration of the same spelling shadows a bound enumerator, decided by token scan | none | `enum {E=4}; { int E; use(E); }`; probe f06 (block enum used twice) | yes (S3) | the depth table and token shadow test (S3) |
| A11 | for-init declarations are not entered in `ast_block_decls[]` (`ast_build_for_stmt_scoped`) | a for-init variable is unknown to the builder while the cond/step/body are built: it binds the outer same-named symbol or none | M1 alias rewrite over the loop's instruction range | `for (int i...)`, shadowing in for-init (probes p33-p40 pass only through M1/M11) | yes (S2) | for-init alias branch of M1 (S4) |
| A12 | `ast_call_result_type` (~130-139, `TYPE_INT` fallback), `ast_indirect_call_proto_sym`; block-scope function declarations are only skipped lexically (`skip_prototype_function_suffix`, dcc_func.c ~1511, called from `parse_local_decl_after_type` ~1518 and the scan twin ~2818) | callee type of an undeclared or block-declared function, or of a call through a pending array/member, is int | nothing (result is truncated to 16 bits; probes C f13/f14/g06/g07, C f08, A f13) | `{ int32_t g(int); g(x); }`, `tab[1](v)` with `tab` a nested-block array of function pointers | the declaration case is a plain missing binding (B1); the pending-object case yes (S3) | the int fallback for declared callees (B1/S3) |
| A13 | `ast_unique_field_by_name` (dcc_ast_classify.c ~1918); users `ast_member_lvalue_type` ~1894/1911, `mir_member_field` ~2329, `mir_try_resolve_deferred_member_address` ~10493 | base struct of `x.m` / `p->m` when the base type is unknown: the field is chosen by name alone; ambiguous names decline (opaque `member`) | M4 | members shared by several tags, block-local tags, anonymous members (probes f12, f20-shmm, f74-anon) | yes (S3: node carries the bound base type) | `ast_unique_field_by_name` and its three callers (S3, S4) |
| A14 | statements are built twice (scan pass `ast_scan_for_stmt` and generate pass) and narrowing proofs build the rest of the block speculatively (`narrow_build_speculative_scope`, `SpecParseState`, dcc_func.c ~2478-2760) | nothing is guessed, but every build sees the same guessed environment | n/a | `try_narrow_local_int_array`, `try_narrow_register_scalar`, `try_narrow_for_counter` consume ASTs with deferred nodes | yes after S3 these ASTs are exact | the "abort speculative parse on declined construct" special cases (S5/S6) |

### 2.2 MIR repair side (M) (all in dcc_mir.c unless noted)

| Id | Where | Guessed | Repaired by / how | Depends on it | Bindable? | Dead when fixed |
|---|---|---|---|---|---|---|
| M1 | `mir_note_declared_alias` ~6011, `alias_*` tables (dcc_mir_internal.h), alias pass in `mir_resolve_deferred_metadata` ~11672-11730, `mir_find_replayed_object` ~1193, `MirObject.bound_name` | the source spelling an instruction was lowered under; renamed `#bN#k` / for-init `#s#i` / static `name#backing` only at replay | rewrite of `insn->name/base_name/object` over `[declaration_placeholders, scope_end)` | every shadowing, for-init, nested static (probe f92: two same-named statics of different type in sibling `switch` cases get the wrong type) | yes: the identifier carries the binding (S2/S4) | alias tables, range rewrite, `mir_find_replayed_object`, `bound_name`, `#b` string tests (S4a) |
| M2 | `mir_named_type` ~8889, `mir.declared_*` tables, `mir_note_declared_symbol` ~5928, `declared_type_unstable`, retype loop in `mir_resolve_deferred_metadata` | type/array/VLA/const of an instruction operand by its name | retyping of loads/stores/addresses/params; array loads become addresses; VLA pointers | nested-block scalars, arrays, VLAs, folded constants | yes (S4a) | the tables, the retype loop (S4a) |
| M3 | `mir_register_deferred_sizeof`, `mir_resolve_deferred_sizeof`, `mir_deferred_sizeof_value` ~1401-1435, `MIR_VLA_SIZE` flag 8, `MAX_DEFERRED_SIZEOF=256` (excess is silently ignored) | `sizeof` of a pending object | metadata walk resolves the node | `sizeof` of nested-block arrays/VLAs/structs | yes (S4b) | the three functions, flag 8, cap |
| M4 | deferred member lowering (~4062-4090), `mir_try_resolve_deferred_member_address` ~10472, `mir_apply_resolved_member_metadata` ~11203, `mir_infer_indirect_pointee_types` ~11055, retry loop ~12200-12290, `memory_flags & 8` | base struct, field type, bit-field data and member-array stride of members reached through pending pointers | resolution after replay; unresolved becomes `MIR_OPAQUE` kind `member` | `p->m`, `a.p->c`, bit-fields, chained members through nested-block pointers | yes (S4c) | those functions, the opaque fallback |
| M5 | `mir_repair_array_subscript` ~9082, `mir_repair_pointer_offset_scaling` ~9022, deferred index loads | element type/stride/dimension of a pending array or pointer | replay dims table | block-local arrays, 2-D arrays, VLA rows, pointer-to-array | yes (S4d) | both functions |
| M6 | `mir_repair_operand_type` ~10896, `mir_operand_wider_than` ~11350, `mir_repair_deferred_conditional_phi` ~11310, `mir_repair_scoped_types` ~11390 (274 lines), `mir_insert_repair_widening` ~11034, `mir_refresh_unprototyped_argument_types` ~11271, `deferred_operand_types` | operation width, signedness, comparison type, `?:` phi type, K&R/variadic argument type | scoped-type propagation, widening, conversion retargeting (the families fixed in commit 27121467) | arithmetic/comparison/`?:`/arguments with pending operands | yes (S4e) | those functions, field `deferred_operand_types` |
| M7 | `mir_difference_operand_deferred` ~2948, `deferred_pointer_difference`, pointer-difference repair ~12403 | whether `a - b` is a pointer difference and its stride | repair divides by the true pointee size | `&v.n - &v.m` with shadowed tags, pointer differences of pending pointers | yes (S4f) | predicate, field, repair |
| M8 | `deferred_incdec_type`, `deferred_conversion_type`, `mir_deferred_conversion_type` ~2108, `mir_deferred_bool_argument_type` ~2128, repairs ~12500-12614 | stored type of `++`/`--`, store/return/argument conversion, `_Bool` normalisation | repair inserts conversions once types are known | narrow/bool/pointer updates and calls with pending operands | yes (S4g) | both fields, helpers, repairs |
| M9 | hidden_sym consumers (A1) | see A1 | | | | S4a |
| M10 | `MIR_COMPOUND_ADDRESS` flag 8 turned into `MIR_OPAQUE` (~12084, kind `compound-literal`) | member address of a compound literal with unresolved base | none (opaque) | compound literals with pending base types | yes (S4c) | the rewrite |
| M11 | `mir_repair_overlapping_probe_home` ~5860, probe-built `mir.objects` with stale offsets | frame home of an object interned by a support probe before the real replay | re-seating the object offset | probes that intern scalars early | vanishes with P1/P2 (S5) | function |

### 2.3 Probe and replay machinery (P)

| Id | Where | What it does / forgets | Bindable? | Dead when fixed |
|---|---|---|---|---|
| P1 | `ast_stmt_supported` `AST_FOR` (dcc_ast_stmt_classify.c ~1190-1290) | replays the for-init span (scan_mode=1, `ast_replay_decl_span` when MIR active, neutralises MIR), saves/restores nlocals, local_size, forren_n, nulabels, static_local_seq, scope_depth, has_call, for_decl_*, scan_mode, nenum; does not save locals[] contents, typedefs, string pool, VLA state, MIR object/alias/declared tables | yes: bound declarators make the gate pure (S5) | the whole branch |
| P2 | `ast_stmt_supported` `AST_COMPOUND` with declarations (~1330-1411) | same for a block (enter_scope, replay each AST_DECL, `mir_neutralize_decl_probe_since`, leave_scope, restore counters) | yes (S5) | the branch |
| P3 | `mir_neutralize_decl_probe_since` ~6116, `mir_neutralize_probe_since` ~6100 | pattern inference: NOPs a probe's MIR unless it sees call, aggregate call, compound address, store-before-aggregate-copy or a volatile-store pattern. Verified hole: `MIR_VA_ARG` (probe C f11: `int *s = va_arg(ap, int *);` in a loop arm runs once at function entry from the probe copy, MIR shows `vaarg` at insn 6 before the loop) | yes: no probe MIR exists once the gate stops replaying (S5) | both functions |
| P4 | `walk_for` (dcc_ast_metadata.c ~276), `enter_for_init_tags`/`exit_for_init_tags`/`leave_for_tags` (dcc_types.c ~406-428), `ast_scan_for_stmt` (dcc_ast_stmt_meta.c ~200), `scan_function_body` second pass | replays for-init to create renames and tags; does not set `enum_scope_base` (so a nested for-init redefining enumerators reports E0520 at replay: probe f42) | partly: the scan pass remains (frame sizing); tag depth bias disappears when tags are bound once (S6) | tag-depth bias helpers (S6) |
| P5 | `ast_capture_struct_value_element` (dcc_ast_capture.c, commit 5c9ff04f) | trial `ast_build_assign_expr` then rewind (lexer, suffix flags, errors, arena) when the element is not a struct value | yes: classify the initializer element by the bound type of the first operand (B3/S6) | the trial parse |
| P6 | `try_scan_inline_local_decl` (dcc_func.c ~399-446), `ast_scan_decl_span`, `scan_compound_literal_if_present` | additional token-level re-parses of declarations | yes (S6) | |
| P7 | `asm_suppress_depth` brackets around speculative parses | inert diagnostics but not a transaction | n/a once probes are gone | |
| P8 | `ast_support_cache_begin` (dcc_ast_support.c ~42) | invalidates predicate memoisation because probes change the visible symbols | yes (S5) | the call sites inside probes |

### 2.4 Gate-versus-builder-versus-lowering mismatches (G)

The gate re-derives types from the live symbol table instead of the bound node.
Counts of by-name lookups: `find_sym(` dcc_ast_classify.c 29, dcc_ast_support.c 35,
dcc_ast_stmt_classify.c 22, dcc_mir.c 11 (+9 `find_local`), dcc_ast_capture.c 4,
`ast_ident_symbol` dcc_ast_build.c 19 / dcc_ast_classify.c 7, `mir_ident_symbol` 29.

| Id | Predicate | Mismatch (verified or by reading) |
|---|---|---|
| G1 | `ast_va_builtin_supported` (dcc_ast_support.c ~1450) | requires bare identifiers that `find_sym` already sees: block-local `va_list`, `*q`, `s.ap`, `aps[i]`, `(void)va_arg(...)` are declined or left as an opaque call (probes C p53-p60, B f73-vnst) |
| G2 | `ast_va_arg_deref_type`, `ast_va_arg_struct_type`, `ast_long_va_arg_self_assign_supported` (dcc_ast_classify.c ~1986-2075), MIR special cases (~4121-4160, ~4833-4880), `ast_expr_is_pointer_assignment_rhs` va branch | `va_arg` is matched as the macro shape `*(T*)__va_arg(ap,sizeof(T))`; cursor must be an identifier found by `find_sym`; the struct stride rule (size<2 -> 2) lives only in MIR |
| G3 | `ast_pointer_expr_type`, `ast_deref_lvalue_type` (~1189-1650), `ast_member_base_type`, `ast_member_lvalue_type`, `ast_index_composite_elem_type`, `ast_struct_addr_expr_supported`, `ast_struct_return_call_assign_supported`, `ast_call_named_args_supported` (dcc_ast_support.c ~1470), `ast_call_struct_arg_supported` | enumerate accepted shapes; the builder can produce others (struct comma/assign/`?:` operands, calls through function pointers returning structs, `*p;`, `arr[c];`, struct arguments to variadic calls) which are declined or (for indirect struct returns) lowered with `MIR verification failed ... has no indirect callee`; identifier bases come from `find_sym`/`find_global` |
| G4 | `ast_dead_expr_supported`, `ast_unsupported_statement_message` | decline messages are generic (`DCC-E1002 unsupported ...`), masking the real cause |

### 2.5 Declaration front end (D)

| Id | Where | Issue |
|---|---|---|
| D1 | `parse_local_decl_after_type` (dcc_decl.c ~1459-1832), `scan_local_decl_after_type` (dcc_func.c ~2767), `scan_static_local_decl_after_type` (~3057) | three copies of the declarator logic that must "reach the identical conclusion" (comments say so); function declarators are skipped; static function-pointer declarators diverge (probes A p84/p90, C f05/f07) |
| D2 | `try_narrow_local_int_array`, `try_narrow_register_scalar`, `try_narrow_for_counter` (dcc_func.c ~2591-2760), `try_const_fold_local` (dcc_decl.c ~288), `local_name_used_ahead` (~2399), `g_ident_counts` / `local_name_address_taken_in_function` (~1150-1170) | the symbol's final type, constness and existence are decided by name-keyed lexical pre-scans; any binding design must reuse these decisions to keep perf baselines |
| D3 | local initializers (`parse_auto_*_initializer*`, `ast_capture_initializer_expr`, `ast_capture_struct_initializer`) | re-parse tokens at replay with `g_ast_init_arena`; omitted-dimension counting (`count_omitted_array_initializer_atoms`) cannot see designators, nested designators or compound literals (probes B f53, f60, f63, A f61) |

### 2.6 Opaque emissions and declines (O)

`MIR_OPAQUE` is emitted only in these places (verified by grep): (a)
`mir_emit_opaque_expr` (~3635), reached from `mir_lower_expr` when
`mir_expr_ast_preflight` rejects the expression (unsupported operator token,
null/cyclic child, `cannot take address of register object`, a call that fails
`mir_call_ast_is_complete`, a cast with type 0, a compound literal without sym)
and from the tail of `mir_lower_expr_impl` (`default:` and every `break;` out of
the kind switch); (b) `mir_lower_stmt` tail (~5633, switch/case/default/goto/label
without a resolved label, flow depth >= `MAX_FLOW`, other kinds) and `break` /
`continue` outside a loop (~5591, ~5603); (c) `mir_capture_struct_initializer`
and `mir_capture_struct_element_copy` when the source lowers to < 0 (tag
`AST_DECL`); (d) M4/M10 rewrites. Guard sites in `mir_lower_expr_impl` that fall
to the opaque tail (found by reading; line numbers of the 5c9ff04f tree):

| Site | Kind | Guard |
|---|---|---|
| ~4028 | `AST_INDEX` | `mir_lower_lvalue_address` returned < 0 |
| ~4067 | `AST_MEMBER` | lvalue address < 0 (ambiguous member name, M4) |
| ~4086 | `AST_COMPOUND_LITERAL` | lvalue address < 0 |
| ~4183, ~4193 | `AST_UNARY` `++/--`, `&` | `mir_lower_incdec` / lvalue address failed |
| ~4218 | `AST_UNARY` `*` | lvalue address < 0 |
| ~4239 | `AST_POSTFIX` | `mir_lower_incdec` failed |
| ~4605-4802 | `AST_ASSIGN` | lhs kind other than ident/member/index/deref when not a struct assignment; address < 0; compound operator without a binary equivalent |
| ~4832, ~4836 | `AST_CALL` | `!mir_call_ast_is_complete`; any `__va_arg` call the special cases did not recognise (guard added in 5c9ff04f) |
| ~4864-4880 | `AST_CALL` | `__va_start` needs 2 identifier args, `__va_end` 1; other shapes fall into generic call lowering and become an extern call to `___va_start` (link failure, probe C f25) |
| ~5050 | default | any kind the switch does not list |

Messages that reject valid C: `unsupported AST statement/for/while/switch/expression statement/return/initializer expression`
(`ast_unsupported_statement_message`, `ast_capture_initializer_expr`,
`ast_process_statement`), `malformed initializer expression`, `MIR emission is
required` (dcc_mir_select.c ~4883, the catch-all). Builtins reaching generic
call lowering: `__va_start`/`__va_end` with a cursor that is not a symbol found
by `find_sym`; `va_copy` is not defined in `stdarg.h` (a C99 name): it becomes an
implicit call to `_VA_COPY` (link failure).

### 2.7 Capacity cliffs (C) (verified with generated programs, frozen snapshot)

| Id | Limit | Observed |
|---|---|---|
| C1 | `mir.declaration_*[1024]` (`mir_lower_stmt` AST_DECL: `if (mir.declaration_count < 1024)` silently skips the placeholder); same for `scope_points[1024]`, `flow_points[1024]` | 1030 sibling blocks each declaring a variable: `MIR emission is required` (1000: correct) |
| C2 | `MAX_FORREN=128` live renames and `MAX_BLOCK_SCOPE_RENAMES=128` per block (every nested-block declaration is renamed `x#bN#k`, so they count) | 130 declarations in one nested block: `fatal: too many block-scope shadow declarations`; 3 nested blocks x 50: `fatal: too many nested for-init scopes` |
| C3 | `AST_BLOCK_DECL_MAX=256` pending spans: later names are silently unrecorded (unreachable today only because C2 trips first) | latent |
| C4 | `MAX_FOR_SCOPES=256` | the 257th for statement with a declaration in one function: `DCC-E1002 unsupported for statement` (misleading; 200 loops hit the separate MIR "function too large" limit first, so use a size-light body) |
| C5 | `MAX_DEFERRED_SIZEOF=256` silently ignored | latent |
| C6 | documented limits left alone: expression depth, `MAX_FLOW=128`, `MAX_SCOPE_DEPTH=64`, statement nesting 128, MIR "function too large" analysis limit | not planned |

---------------------------------------------------------------------------
## 3. Target design ("bind at declaration, allocate at replay")

Goal state: an identifier node is built with its final `sym`, `type` and (for
enumerators) folded value; no later stage looks a local up by name, retypes it,
re-orders its operands, or guesses its members. The mechanism has four parts.

1. One declarator front end (S1). The three hand-synchronised parsers collapse
   into `decl_resolve_declarator()` (parse the declarator and decide: internal
   name, final type after the existing narrowing/const-fold/prune decisions,
   array dims/stride, VLA flag, function-pointer prototype, storage, qualifiers)
   and `decl_install_local()` (allocate the frame slot, register the Sym, emit
   debug/MIR). Resolve has no side effect on frame, MIR or scope stacks except
   what the caller asks for; scan, replay and bind call the same resolve.
2. Bind at the declaration (S2). `ast_build_compound_stmt` and
   `ast_build_for_stmt_scoped` call `ast_bind_decl_span()` where they call
   `ast_decl_span_bind_tags()` today (same walk, so nothing is parsed twice). It
   resolves every declarator of the span and stores `AstBoundDecl` records
   (source name, internal name, arena-owned `struct Sym` clone with offset
   unset, decision flags) on the `AST_DECL`, replacing `DeclBinding`/`DeclSpan`
   token guesses. A build-time scope stack (blocks, for statements, switch/case
   bodies share the block rules) answers `ast_lookup_name()`; it mirrors the
   rename counters (`block_seq`, per-block ordinal, `for_seq`, static backing
   names) so the bound internal name equals the one replay will assign (checked
   by an audit, see S2).
3. Bind at the identifier (S3). `ast_build_primary` resolves each identifier
   through `ast_lookup_name()` (bound declarator, enumerator, live symbol), sets
   `n->sym` and `n->type`, and reports an unresolved name immediately. All
   by-name re-derivation (`find_sym(n->sval)`, `ast_ident_symbol`,
   `mir_ident_symbol`) becomes `n->sym`. The guess fields and heuristics (A1-A13)
   are deleted, so MIR never sees a deferred flag (S4 deletes the repairs).
4. Replay adopts (S5/S6). The gate becomes pure (no speculative replay: P1-P3),
   and replay performs only what is genuinely late: frame allocation in source
   order (so offsets, perf and `.DBG` output stay identical), initializer
   capture, VLA allocation, debug events. Frame offset is an allocation
   property, not a name/type/constant: it is copied into the bound Sym at
   install, and MIR objects take it from there.

Why allocation stays at replay: frame slots are monotonic, scan and generate
passes must agree, and build-time temporaries (`#modfill`, `#licm`, `#itmp`,
`#dmq`, compound-literal and struct-return temps) are allocated at build and
lowering time; moving declaration allocation to build time would reorder slots
and risks displacement-size changes (perf baselines are zero tolerance). If an
executor finds a cheaper exact-order scheme, it must prove raw `.MAC`/`.DBG`
identity (gate RG) before adopting it.

Decision gate before S3 (S2 exit criteria): the audit proves, over the whole
corpus and the fuzz windows, that for every nested-block and for-init
declarator the bind-time `AstBoundDecl` equals the live Sym the replay creates
(type, size, dims, elem_size, array_len, flags, vla, const value, internal
name). The narrowing/const-fold/prune decisions are lexical look-aheads
(`try_narrow_*` build the rest of the block speculatively, `local_name_used_ahead`
scans tokens); they must give the same answer at bind time. If they cannot,
stop and report: the fallback is to bind the declared C type and carry the
narrowed storage type separately, which is acceptable only if raw output and
perf stay identical.

Non-goals: do not touch the exact schedules (`dcc_mir_machine_*.c`), the
runtime, peephole, or the narrowing/optimisation policies themselves.

---------------------------------------------------------------------------
## 4. Batches

Overview (risk ascending within a tier; waves and worktrees in 5.2):

| Batch | Title | Tier | Needs | Output change |
|---|---|---|---|---|
| B0 | Counters, parent compiler, corpus stats | 0 | - | none |
| B1 | Block-scope function declarations; static function-pointer locals | 1 | B0 | fixes only |
| B2 | Pointer-to-array declarators, row pointer difference | 1 | B0 | fixes only |
| B3 | Local initializer forms | 1 | B0 | fixes only |
| B4 | Compound literals | 1 | B0 | fixes only |
| B5 | Typed `va_*` builtins, `va_copy`, lvalue cursors | 1 | B0 | fixes only |
| B6 | For-init tag/enum declarations | 1 | B0 | fixes only |
| B7 | Capacity cliffs | 1 | B0 | none (limits removed) |
| B8 | Remaining struct-value contexts | 1 | B0 | fixes only |
| S1 | One local-declarator front end | 2 | B1 B2 B3 merged | none (RG) |
| S2 | Bind block/for-init objects at the declaration + audit | 2 | S1 | none (RG) |
| S3a-c | Identifiers bound at build; guesses A1-A13 deleted | 2 | S2 | diagnostics only |
| S4a-g | MIR stops repairing; M1-M11 deleted | 2 | S3 | none (RG) |
| S5a-d | Pure gate; probes P1-P3, P8, M11 deleted; `find_sym` replaced by `n->sym` | 2 | S3 (S4a for P3) | fixes (GL6) |
| S6 | Replay adopts bindings; initializers built at bind time (optional) | 2 | S5 | none (RG) |
| S7 | Close the late-binding gaps; promote repros | 2 | S3 S4 S5 B5 | fixes |
| S8 | Remove scaffolding; docs; final gates | 2 | all | none |
| B9 | Non-binding odds and ends (optional) | 3 | - | fixes |

Every batch: start by parking its repros (0.6) and confirming the failure on
the live build with the 0.3 harness; end with SG (and RG where marked), the
listed focus apps, the fuzz windows named, a commit that lists the removed
code, and the compiler-bugs.md rows.

FOCUS app list (names from `tests/`; run with `runall.py --apps ... --mode full`):
`tblkabi tblkarg tblkbind tblkcast tblkcnv tblkcopy tblkdefr tblkdiv tblkdtag tblkenum tblkhide tblkmem tblkncmp tblkneg tblkptr tblkpv tblkret tblkshd tblkstor tblktern tfuzzblk tfuzzcl2 tfuzzcl3 tfuzzcl4 tfuzzcl5 tfuzzcl6 tfuzzclo tstatshd tszmdim tcanest tupdprov tcmpval tvastruc tstruct tdiscagg tstrcond tstrval tvariad tvapinit tvalong tvaiyhom tfpwidx tdbgin tanonagg a1` (the `tblk*` list is a snapshot: refresh it with `ls tests/tblk*.c`).

### B0. Counters, parent compiler, corpus statistics (scaffold, no output change)

* Scope: measurement only. Lets every later batch prove a repair is dead
  (count 0 over corpus + windows) instead of arguing it.
* Steps: (1) record `git rev-parse HEAD`, `./dcc --version`; build the parent
  compiler copy `build/dcc-parent` for gate RG. (2) Add `bind_stat(key)` (new
  tiny function in `dcc_diag_emit.c`, prototype in `dcc.h`; counters in
  `dcc_state.c`), printed once per function to stderr as
  `; BIND-STATS fn=NAME key=count ...` only when `DCC_BIND_STATS` is set.
  Call it at: A1 (`hidden_sym` set), A2 (`deferred_types` set; `ast_expr_base_ident_unresolved` true),
  A4 (`ast_integer_by_form` consulted with a hidden/unresolved ident; reverse performed), A5
  (`sz_deferred_ident_type` used; `ast_expr_type_for_sizeof` int default for an unresolved
  ident), A7 (`peek_type` differs from the real rhs type), A10, A12 (`ast_call_result_type`
  int fallback), A13 (`ast_unique_field_by_name` consulted), M1 (alias rewrite changes an
  insn), M2 (retype changes a type), M3-M8, M10, M11 (each repair that changes
  an instruction), P1/P2 (probe invoked), P3 (insn neutralised / preserved). (3) `scripts/bind-stats.py`: compile every
  `tests/*.c` and `tests/extended` source in peep and nopeep with
  `DCC_BIND_STATS=1`, aggregate per key, list the apps per key into
  `build/bind-stats-<rev>.tsv` (follow the style of `scripts/mir-migration-census.py`; Python 3.9
  safe: `from __future__ import annotations`). (4) Run it on the corpus and on the
  fuzz windows' generated programs (`clang-oracle-fuzz.py --generate SEED prog.c` for
  each seed of BLK1/BLK2). Keep the stats file under `build/` (generated, never committed).
* Files: `dcc_diag_emit.c`, `dcc.h`, `dcc_state.c`, `dcc_ast_build.c`, `dcc_ast_sizeof.c`,
  `dcc_expr.c`, `dcc_ast_classify.c`, `dcc_ast_stmt_classify.c`, `dcc_mir.c`, `scripts/bind-stats.py`.
* Tests: a unit test in `scripts/tests` that the env var is off by default and that stderr
  output is absent without it. Gates: RG (raw output identical, stderr aside) + SG.
* Dead code: none yet. Risk: negligible (stderr only). Scaffold: removed by S8.

### B1. Block-scope function declarations; static function-pointer locals (GD4, GD3)

Scope: two missing bindings in the declaration front end. No deferral logic is
touched. Parallel group W1 (do B1 then B2 in the same worktree).

Repros (park first; add `#include <stdint.h> <stdio.h>`):

```c
/* GD4 f13-bdcl: expected 300000, got -27680 (low 16 bits). Same with `extern`,
   at function top level, uint32 (10241 vs 4000000001), float (0 vs 12). */
int main(void) { { int32_t g2(int32_t, int8_t); int8_t c = 3;
  printf("%ld\n", (long)g2(100000, c)); } return 0; }
int32_t g2(int32_t a, int8_t b) { return a * b; }
/* GD4 f21-bsr: `unsupported AST statement near '{'` ; f23: `extern int32_t *gp(void);` same */
struct V { int16_t x, y; };
int main(void) { { extern struct V gs(int16_t); printf("%d\n", gs(3).y); } return 0; }
struct V gs(int16_t k) { struct V r; r.x = k; r.y = (int16_t)(k * 2); return r; }
/* GD3 f84-stab (E0201 undeclared 'tab'); f05-sfp: `static int (*fp)(void) = fn;` E1003; f07-sfpt: link failure _Q */
static int32_t twice(int32_t x) { return x * 2; }  static int32_t neg(int32_t x) { return -x; }
int main(void) { { static int32_t (*tab[2])(int32_t) = { twice, neg };
  printf("%ld\n", (long)tab[1](5)); } return 0; }
static int fn(void) { return 42; }  typedef int (*fp_t)(void);
static void f(void) { static fp_t q = fn; printf("%d\n", q()); }   /* function level: no storage emitted */
```

Root causes (verified): GD4: `parse_local_decl_after_type` (dcc_decl.c ~1518) and
its scan twin (dcc_func.c ~2818) call `skip_prototype_function_suffix()` when a
declarator is followed by `(`: the function declaration is consumed and nothing
is declared, so the call is typed by the implicit-int fallback (A12) or, for a
struct/pointer result, the gate declines. GD3 (verified symptoms, cause by
reading): static locals go through `scan_static_local_decl_after_type`
(dcc_func.c ~3057) in both passes, which has no function-pointer / array-of-function-pointer
declarator handling and does not emit initialised data for them (a static pointer to
function inside a nested block works, at function level it does not: the three
declarator copies, D1, have diverged).

AST-level fix (bind at the declaration):
1. GD4: add `ast_decl_span_bind_functions()` next to `ast_decl_span_bind_tags()`
   (dcc_ast_build.c): for each declarator of a block declaration span that is
   followed by `(` (and is not a parenthesised function-pointer declarator), parse
   the prototype with the same helpers the file-scope path uses
   (`parse_function_or_global` prototype parse, `clear_parsed_prototype`,
   `copy_funcptr_prototype_to_sym`) and declare the function symbol (storage
   `SC_FUNC`, extern linkage) through the same routine as a file-scope
   declaration, idempotently; report `conflicting types` exactly as file scope does.
   The call site, gate and MIR then find the callee through `find_global` and use its
   real return type; delete the int fallback for declared callees. Replay and the scan
   twin must stop skipping: they call the same "declare function" routine (idempotent).
   Also cover the function-top-level form (`process_compound` path).
2. GD3: route static-local declarators through the same declarator parse as automatic
   locals (`parse_parenthesized_array_declarator`, `parse_funcptr_declarator`,
   function-pointer arrays), then reuse the data emission used for file-scope
   `static T (*tab[2])(...) = {..}` (first confirm that file-scope form works; fix there if not).
   Emit storage and the initialised words with `sym_asm_name`. Keep `enter_static_local_rename`.

Files/functions: `dcc_decl.c` (`parse_local_decl_after_type`), `dcc_func.c`
(`scan_local_decl_after_type`, `scan_static_local_decl_after_type`,
`skip_prototype_function_suffix`, file-scope prototype helpers), `dcc_ast_build.c`
(`ast_decl_span_bind_tags` sibling, `ast_scan_decl_span`), `dcc_symbols.c` (function declare
helper), `dcc_data.c` (static initialiser data), `dcc_ast_classify.c` (`ast_call_result_type`).

Tests: `tests/tblkfdec.c` (block-scope declarations of int32/uint32/float/pointer/
struct-returning functions, `extern` and plain, nested and function-level, call
before definition, narrow parameters, redeclaration in an inner block, compatible
redeclaration); `tests/tstfptr.c` (static function-pointer scalar, typedef'd, array,
in struct member, function level and nested block, persistence across calls);
`tests/diagnostics/blk-fn-conflict.c` (conflicting block-scope prototype).
compiler-bugs.md rows: `| Found probing builtins and calls | A function declared in a block (or with extern) was skipped as text and never bound, so its calls were typed int: a 32-bit or float result was truncated and a struct or pointer result was declined. The declaration now declares the function symbol when the block is built | [tblkfdec.c](tests/tblkfdec.c) |` and `| Found probing static locals | A static local function pointer, or array of them, was not parsed as a declarator (undeclared identifier, malformed statement, or no storage) | [tstfptr.c](tests/tstfptr.c) |`.

Dead code: the `skip_prototype_function_suffix` calls for block declarations; A12's
int fallback for declared callees. Risks: block declarations leak to a global function
table (C scope is the block; dcc's function table is global: acceptable, but never let a
later conflicting file-scope definition silently win: keep the type check); static data
naming under the 6-character M80 limit. Gates: SG; focus `tblk*`, `tstatshd`, `tfpwidx`,
`tvariad`; fuzz: frontend 1-34, BLK1.

### B2. Pointer-to-array declarators, row pointer difference (GD1 function scope, GD2, GD12)

Scope: array-row geometry must travel on the AST node instead of being re-found
through the symbol's dimension table. Group W1 after B1.

```c
/* GD1 f86-szpa: expected 12, got 4 (function scope) */
int main(void) { int32_t m[2][3] = {{1,2,3},{4,5,6}}; int32_t (*q)[3] = m;
  printf("%ld\n", (long)sizeof *q); return 0; }
/* GD1 f14-pa2d (nested block): expected 4, got -829 ; p87-p89 for-init/if/switch/while bodies */
int main(void) { { int16_t m[2][2] = {{1,2},{3,4}}; int16_t (*row)[2] = m; printf("%d\n", row[1][1]); } return 0; }
/* GD2 f14-ptdf: E1002 unsupported expression statement near 'printf' */
int main(void) { int16_t m[2][2][2] = {{{1,2},{3,4}},{{5,6},{7,8}}}; int16_t (*row)[2] = m[1];
  printf("%ld\n", (long)(row - m[0])); return 0; }
/* GD12 f12-parr: unsupported initializer expression */
static int32_t gs[3] = {1,2,3}; static int32_t (*garr(void))[3] { return &gs; }
int main(void) { long r = (*garr())[2]; printf("%ld\n", r); return 0; }
```

Root cause (symptoms verified; mechanism to confirm in step 1 with
`DCC_AST_DUMP=1` and `DCC_MIR_REPORT=1`): the parenthesised-array declarator stores row
geometry in the Sym (`g_ptr_array_dim_count`, `g_ptr_array_elem_size`, dims;
dcc_decl.c ~1690) while `Sym.type` stays `T *`. Nodes `*q`, `q[i]`, `q + 1`, `q - p` get row
size back only through `ast_expr_is_array_row` / `ast_index_array_row_ptr_type` /
`ast_pointer_expr_type`, which look the Sym up by name; `sizeof *q` takes the element size;
a block-local `q` is not in the symbol table when its uses are built (A1-A4), so the stride is
wrong there (that block-scope half belongs to S7). A function's return type carries no row
geometry, so `(*garr())[2]` has nothing to index with.

AST-level fix: add to `struct AstNode` the row geometry of a pointer-to-array value
(`row_elems`, `row_elem_type`/`row_bytes`; initialise in `ast_new`, dcc_ast.c), set by the
builder for identifiers whose Sym has `g_ptr_array_*` dims, for `*p`, `p[i]` (row result),
`p + k`, `p - q`, function-call results (give function Syms `ret_row_*` copied by
`copy_funcptr_prototype_to_sym`), and compound `m[0]` (array row decays to pointer-to-row).
Consumers read the node: `ast_sizeof_expr_value`/`dcc_ast_sizeof.c` (`sizeof *q` = row_bytes),
`ast_pointer_expr_type` (admit row operands), pointer difference lowering divides by row_bytes.
No repair: when the geometry cannot be computed the builder reports the precise error.

Files: `dcc_ast.h`, `dcc_ast.c`, `dcc_ast_build.c`, `dcc_ast_sizeof.c`, `dcc_ast_classify.c`,
`dcc_ast_support.c`, `dcc_decl.c`/`dcc_func.c` (store `ret_row_*`), `dcc_mir.c` (row stride in
deref, index and pointer difference).

Tests: `tests/tptarow.c`: sizeof of `*q`, `q[i][j]`, `q + 1`, `*(q + 1)`, row difference 2-D and 3-D, rows passed to
and returned from functions; the nested-block variants stay parked until S7 (they depend on S3).
Row `compiler-bugs.md`: `| Found probing declarators | A pointer to array (int32_t (*q)[3]) lost its row: sizeof *q was the element size and a row difference or a function returning pointer to array was declined. The AST node carries the row geometry now | [tptarow.c](tests/tptarow.c) |`.
Dead code: the by-symbol row recovery branches (`ast_expr_is_array_row` Sym lookups). Risks: 2-D
perf rows (`tszmdim`, `a1`, `tblkcopy`, `tfuzzclo`) must not move; M5 (`mir_repair_array_subscript`)
still exists and must see the same geometry. Gates: SG; focus `tszmdim a1 tblkcopy tfuzzclo tcanest`;
fuzz BLK1, BLK2.

### B3. Local initializer forms (GD5 arrays, GD6, GD7, GD8)

Scope: initializer counting and lowering gaps in dcc_decl.c / dcc_expr.c / static data. Group W2.

```c
/* GD5 f53-iarr (local forms E0904 too many initializer elements; static global forms work) */
struct m { int32_t a, b; };
static int32_t f3(void) { struct m a[] = { [1] = { 3, 4 } }; return a[1].b; }
static int32_t f4(void) { int32_t a[] = { [3] = 1 }; return (int32_t)(sizeof a / sizeof a[0]); }   /* 4 */
/* GD5 f60-isiz */
int main(void) { int32_t g[][2] = { { 1, 2 }, { 3, 4 }, { 5, 6 } }; printf("%d\n", (int)(sizeof g / sizeof g[0])); return 0; }
/* GD6 f59-istr: prints "^a  ab cd" instead of "ab cd ab cd" (global form is right) */
int main(void) { char t[2][4] = { "ab", "cd" }; printf("%s %s\n", t[0], t[1]); return 0; }
/* GD7 f61-ibit: a is lost: expected "2 2 7" got "0 2 7" ({1, i, 7} is fine) */
struct bf { unsigned a : 3; unsigned b : 5; int32_t n; };
int main(void) { int i = 1; struct bf t = { i + 1, 2, 7 }; printf("%u %u %ld\n", (unsigned)t.a, (unsigned)t.b, (long)t.n); return 0; }
/* GD8 f52b-ids: E1107 expected '=' near '.'  (file-scope static initializer) */
struct m { int32_t a, b; };  struct o { struct m in; int32_t c; struct m two[2]; };
static struct o g1 = { .two = { [1].b = 8, [0].a = 3 } };
int main(void) { printf("%ld\n", (long)g1.two[1].b); return 0; }
```

Root causes: GD5: `count_omitted_array_initializer_atoms` / `_top_elems` (dcc_expr.c, used in
`parse_local_decl_after_type` ~1560-1590 and its scan twin) count elements textually and ignore `[k] =` designators
(extent = highest designated index + 1, C99 6.7.8p22) and mishandle the `inner`
multiplier for `T g[][2]`; the dimension becomes 0 and every element is "too many".
GD6: `parse_auto_array_initializer_level` has no case for a string literal at the innermost
dimension of a multi-dimensional char array. GD7 (mechanism to confirm): constants
of one bit-field storage unit are accumulated (`bitfield_init_part`) and stored when the unit
completes, overwriting a non-constant store made earlier to the same unit. GD8: the file-scope
static initializer parser lacks a `[i].member` designator chain inside a nested brace.

AST-level fix: one function `initializer_array_extent(type, ...)` (token walk with brace
and designator tracking, no parsing of values) used by both declarator copies (and by
B4 for `(T[]){...}`); GD6 string-at-last-dimension branch calling `capture_local_string_initializer`;
GD7 store non-constant bit-field elements after (or merged into) the constant unit with a
read-modify-write through `mir_capture_bitfield_init_expr`; GD8 extend the static
designator parser to chains starting with `[i]` after `.member = {`.

Files: `dcc_expr.c`, `dcc_decl.c`, `dcc_func.c` (scan twin), `dcc_mir.c` (`mir_capture_bitfield_init_expr`,
`mir_capture_init_char_array`), static initializer parser in `dcc_func.c`/`dcc_data.c`.
Tests: `tests/tinitfrm.c` (all of the above plus: designated multi-dimensional, designators with gaps and
overrides, `sizeof` of omitted-dimension arrays, partial zero fill) with clang baselines.
Row: `| Found probing initializer forms | Omitted array dimensions are counted from designators, `T g[][2]` locals work, a local `char t[2][4] = {"ab","cd"}` is filled, a non-constant bit-field element is kept next to constant ones, and `.two = { [1].b = 8 }` parses | [tinitfrm.c](tests/tinitfrm.c) |`.
Dead code: none (the textual counters are replaced, not repaired). Risks: omitted-dimension counting
feeds frame size in the scan pass and the generate pass: both must agree (S1 later unifies). Gates: SG;
focus `tstruct`, `tvapinit`, `tanonagg`, `tfuzzcl*`; fuzz frontend 1-34, BLK1.

### B4. Compound literals (GD5 unsized, GD9, GD10, GD11)

Scope: compound literal binding. Group W3.

```c
/* GD5 f61-usz: E0904 too many initializer elements (sized (T[3]){..} works) */
int main(void) { int16_t *a = (int16_t[]){ 1, 2, 3 }; printf("%d %d %d\n", a[0], a[1], a[2]); return 0; }
/* GD9 f70-szar / f75-szcl: MIR emission is required */
int main(void) { printf("%ld %ld\n", (long)sizeof((int16_t[3]){ 1, 2, 3 }), (long)sizeof((int32_t){ 1 })); return 0; }
/* GD10 f72-clcl (inside a block): expected 7, got 202505956 */
struct S { int32_t a, b; };
static int32_t sum(struct S s) { return s.a + s.b; }
static int32_t first(const int32_t *p) { return p[0] + p[1]; }
int main(void) { { printf("%ld\n", (long)sum((struct S){ first((int32_t[2]){ 1, 2 }), 4 })); } return 0; }
/* GD11 f20-cpl (function scope): expected 22, got 0 */
struct A { int8_t m1; int8_t pad; int16_t m2; };
int main(void) { struct A a = { 11, 0, 22 }; struct A **p = &(struct A *){ &a }; printf("%d\n", (*p)->m2); return 0; }
```

Root causes: GD5: the literal builder takes `(T[])` as one element (extent from B3's function is
needed); GD9: `sizeof` of an `AST_COMPOUND_LITERAL` is not evaluated by `ast_sizeof_expr_value`
although the literal's Sym (`node->sym`, created at build) already has its size, so
lowering emits a deferred `MIR_VLA_SIZE` (M3) that nothing resolves; GD10 (hypothesis: confirm with
`DCC_MIR_REPORT=1`): the inner literal's frame slot is shared with or overwritten by the
outer one when both appear in one call argument list inside a replayed block
(`compound_literal_seq` ordering between build, scan and replay); GD11 (hypothesis): a
literal of pointer type used as an address-taken object is initialised as an aggregate or its
store is dropped in the scalar branch of `ast_replay_compound_literal`.

AST-level fix: bind the literal's array extent and Sym at build (`n->sym`, `n->type`, size); `sizeof`
folds from the Sym; fix the slot allocation so that scan, build and replay assign the literal
sequence identically (one allocation site, adopted by the replay); pointer-typed literal stores
through the scalar path.
Files: `dcc_ast_build.c` (compound literal builder), `dcc_ast_metadata.c` (`ast_replay_compound_literal`),
`dcc_ast_sizeof.c`, `dcc_ast_support.c`, `dcc_mir.c` (`MIR_COMPOUND_ADDRESS`, `mir_begin_compound_literal`).
Tests: `tests/tcmplit.c`; rows: `| Found probing compound literals | Unsized array literals take their extent from the initializer, sizeof of a literal folds, a literal nested in another literal's call argument inside a block has its own storage, and the address of a pointer literal is initialised | [tcmplit.c](tests/tcmplit.c) |`.
Dead code: none directly (M10, S4c, removes the opaque rewrite once this is bound).
Risks: literal slot order changes frame layout: use RG on the corpus and accept only offset diffs that
leave perf and `.DBG` fixtures unchanged. Gates: SG; focus `tfuzzcl*`, `tcanest`, `tdbgin`; fuzz BLK1, frontend 1-34.

### B5. Typed `va_*` builtins, lvalue cursors, `va_copy` (GV1-GV4; unblocks GL7/GL8)

Scope: stop matching the `va_arg` macro's shape; bind the builtins as typed AST nodes.
Group W4. Block-local `va_list` and nested-block struct stores need S3 (kept parked, closed by S7).

```c
/* GV1 f15 (CF E1002 unsupported expression statement near '__va_start'), cursors *q, s.ap, aps[1], pc->ap */
static int32_t f(int32_t n, ...) { va_list ap; va_list *q = &ap; int32_t t;
  va_start(*q, n); t = va_arg(*q, int32_t); va_end(*q); return t; }
/* GV2 f09/f18: link failure undefined symbol _VA_CO (stdarg.h has no va_copy) */
static int32_t g(int32_t n, ...) { va_list ap, bp; int32_t t; va_start(ap, n); va_copy(bp, ap);
  t = va_arg(bp, int32_t); va_end(bp); va_end(ap); return t; }
/* GV3 f20-vapt: all CF */  struct S { int32_t a, b; };
F(p1, r = va_arg(ap, struct S *)->b)   F(p2, v = *va_arg(ap, struct S *))   /* and (void)va_arg(ap, struct S); */
static int32_t b2(const char *fmt, ...) { va_list ap; int32_t t = 0; va_start(ap, fmt);
  for (; *fmt; fmt++) if (*fmt == 's') t += *va_arg(ap, const char *); va_end(ap); return t; }   /* C f10: unsupported for statement */
/* GV4 f01-vcal: f(0, mk(1)) with struct mk(): CF unsupported expression statement near 'f' */
```

Root causes (verified by reading): `va_arg(ap,T)` expands to `(*(T *)__va_arg(ap,sizeof(T)))` and the
compiler recognises that exact shape in five places (G2), each requiring the cursor to be an identifier
that `find_sym` already knows (`ast_va_builtin_supported`: G1); `__va_start`/`__va_end` MIR
lowering (dcc_mir.c ~4864) is also identifier-only and otherwise falls to generic call lowering (link
failure `___VA_`); `va_copy` is not defined at all and an unknown call is an implicit declaration.

AST-level fix (bind at build):
1. `dcc_ast.h`: new kinds `AST_VA_START` (a = cursor lvalue, b = last parameter ident), `AST_VA_ARG`
   (a = cursor lvalue; `type` = the fetched type T bound at build), `AST_VA_END` (a), `AST_VA_COPY` (a = dst, b = src).
   Update `ast_kind_name`, `ast_dump`, the MIR coverage loop bound (`for (kind = AST_NONE; kind <= AST_DIVMOD_CALL; ...)`
   near the end of dcc_mir.c), `mir_expr_ast_child`, every AST walker that lists `AST_CALL`
   (grep `AST_CALL` in dcc_ast_support.c, dcc_ast_classify.c, dcc_ast_stmt_classify.c, dcc_ast_sizeof.c,
   dcc_ast_capture.c, dcc_ast_metadata.c, dcc_ast_stmt_meta.c, dcc_mir.c; AST_DIVMOD_CALL is the precedent for a
   synthesised kind) and `ast_expr_has_side_effects`/reference walkers (va_arg and va_start have side effects).
2. `stdarg.h`: `va_arg(ap,type)` becomes `__va_arg(ap,type)` with the second argument a type name, parsed in the
   builder the way `__offsetof` is (`ast_build_primary`, TOK_ID branch); add
   `#define va_copy(d,s) __va_copy(d,s)`. grep the repo (`stdio.h`, `stdlib.h`, tests, docs, DCCRTL) for other users of
   `__va_arg` before changing the macro.
3. Builder: recognise the four names at call construction, parse arguments as assignment expressions, require the
   cursor to be an lvalue (identifier, member, index, dereference) whose bound type is `char *`; report a precise
   diagnostic otherwise. An identifier with no symbol (a pending nested-block `va_list`) is declined exactly as today
   until S3: do not add a "pending" state.
4. Gate: accept the new kinds anywhere an rvalue is allowed (statement, `(void)` cast, member base `va_arg(...).m`, deref
   `*va_arg(ap, T *)`, struct values via the aggregate predicates, `+=`, loop bodies).
5. MIR lowering: when the cursor is a plain bound local/param keep today's named instructions (`MIR_VA_START/MIR_VA_ARG/MIR_VA_END`;
   byte-identical output, zero perf change); for any other lvalue lower with ordinary MIR: `addr = mir_lower_lvalue_address(a)`,
   `cur = LOAD_INDIRECT addr`, `STORE_INDIRECT addr, cur + step` (step = size, 2 for 1-byte structs, as now), value =
   `cur` for aggregates or `LOAD_INDIRECT cur`; `va_start` stores `&last + slot size`; `va_copy` is a pointer store.
   No new emitter is needed.
6. Delete: `ast_va_builtin_supported`, `ast_va_arg_deref_type`, `ast_va_arg_struct_type`,
   `ast_long_va_arg_self_assign_supported` and its MIR special case, the `__va_arg` branch of
   `ast_expr_is_pointer_assignment_rhs`, the va guard in `ast_struct_addr_expr_supported`, the va special cases in
   `mir_lower_expr_impl` (~4121-4160 struct va_arg; ~4833-4880 `__va_arg` guard and `__va_start/__va_end`), the
   `"__va_*"` names in `ast_call_named_args_supported`. GV4: extend `ast_call_arg_supported` so a struct-valued
   variadic argument may be any aggregate rvalue the gate accepts (shared with B8).

Files: `stdarg.h`, `dcc_ast.h`, `dcc_ast.c`, `dcc_ast_build.c`, `dcc_ast_classify.c`, `dcc_ast_support.c`,
`dcc_ast_stmt_classify.c`, `dcc_ast_capture.c`, `dcc_ast_metadata.c`, `dcc_mir.c`, docs
(`docs/docs/en/standard-lib/10-stdarg.md`, conformance table C99 additions: `va_copy`).
Tests: `tests/tvatyp.c` (all cursor forms at function level; helpers taking `va_list *`; `va_copy`; struct `va_arg` in
every context; `*va_arg(ap, const char *)` in a loop), `tests/diagnostics/va-arg-lvalue.c` (non-lvalue cursor, wrong type);
the existing `tvastruc tvariad tvapinit tvalong tvaiyhom` perf rows must not move. Rows:
`| Found probing builtins | va_start, va_arg, va_end now accept any va_list lvalue (*q, s.ap, aps[i]) and va_copy exists; the builtins are typed AST nodes instead of a recognised macro shape and are never lowered as a call | [tvatyp.c](tests/tvatyp.c) |`.
Risks: new AstKind in every walker (missing one silently declines: add a unit check that dumps and walks a tree of each
kind); `stdarg.h` change affects user code that defines its own macro. Gates: SG; focus `tvastruc tvariad tvapinit tvalong
tvaiyhom`; fuzz BLK1 (varargs feature), frontend 1-34. Dead code: G1, G2.

### B6. For-init non-object declarations and nested for scoping (GF1, GF2)

Group W5.

```c
/* GF1 f41-etag / f41-stag: E1002 unsupported for statement near 'for' (clang accepts the extension) */
int main(void) { int n = 0; for (enum { P, Q }; n < 3; n++) printf("%d ", n); return 0; }
int main(void) { int n = 0; for (struct t { int16_t a; }; n < 3; n++) printf("%d ", n); return 0; }
/* GF2 f42-nfor: E0520 duplicate enum constant near ',' (sibling and block redefinition are fine) */
int main(void) { for (enum { A = 1, B } e = A; e <= B; e++) {
    for (enum { A = 10, B = 20 } f = A; f <= B; f += 10) printf("%d ", f); }
  return 0; }
```

Root causes (verified): GF1: `ast_stmt_supported` `AST_FOR` (dcc_ast_stmt_classify.c ~1262) rejects when
`decl_object_count == 0 || decl_saw_nonobject`. GF2: `ast_build_for_stmt` sets `enum_scope_base` (duplicate
check in dcc_types.c ~1067 scans `enum_scope_base..nenum_consts`), but `walk_for` (dcc_ast_metadata.c), the gate probe
(P1) and `ast_scan_for_stmt` replay the for-init without doing so, so the nested for's enumerators collide with the
outer for's at replay.
AST-level fix: GF1: accept a for-init declaration that declares no object but defines a tag or enum
(`DeclSpan.defines_tag`), keeping function declarations, typedefs and storage classes rejected with a
precise diagnostic (C99 6.8.5p3) instead of `unsupported for statement`; document it in the conformance table
("Extensions accepted for compatibility"). GF2: mirror the build in the replay: in `walk_for`, in the P1 probe and
in `ast_scan_for_stmt` save `enum_scope_base`, set it to `nenum_consts` before replaying the init, restore after the
loop (the build already restores `nenum_consts`).
Files: `dcc_ast_stmt_classify.c`, `dcc_ast_metadata.c`, `dcc_ast_stmt_meta.c`, `dcc_ast_build.c`,
`dcc_diag_emit.c` / `scripts/diagnostics.py` (new message to code mapping), docs.
Tests: `tests/tforinit.c` (tag-only struct/union/enum, nested/sibling/block redefinitions, enumerators in cond/step/body, sizeof
after the loop), `tests/diagnostics/for-init-func.c` (function declaration in for-init).
Row: `| Found probing for-init declarations | A tag or enum declared without an object in a for initializer is accepted, and a nested for may redefine its outer for's enumerators (the replay now scopes them like the build) | [tforinit.c](tests/tforinit.c) |`.
Dead code: none now (P4's enum special-casing disappears in S6). Risks: low. Gates: SG; focus `tvastruc tblkdtag`;
fuzz frontend 1-34, BLK1.

### B7. Capacity cliffs (GK1-GK4)

Group W6. No output change except that programs which failed now compile.

Verified failures (frozen snapshot): 1030 sibling blocks each declaring a variable: `MIR emission is required`
(1000 is fine); 130 declarations in one nested block: `fatal: too many block-scope shadow declarations`; 3 nested
blocks x 50 declarations: `fatal: too many nested for-init scopes`; the 257th for statement with a declaration:
`DCC-E1002 unsupported for statement`.
Fix: replace the fixed tables with growable ones, or fail with an accurate "limit" diagnostic where growth is
unreasonable; no silent skips.
* `mir.declaration_placeholders/scope_ends/scope_labels/nodes/consumed[1024]`, `scope_points[1024]`,
  `flow_points[1024]` (dcc_mir_internal.h; guards `< 1024` in `mir_lower_stmt` AST_DECL, AST_COMPOUND,
  flow/break/continue/goto emission and `mir_begin_declaration`): growable (realloc doubling, reset per function, freed in `mir_end_function`).
* `MAX_FORREN` / `MAX_BLOCK_SCOPE_RENAMES` and the static `renamed[MAX_SCOPE_DEPTH][MAX_BLOCK_SCOPE_RENAMES][64]`
  buffers in `enter_block_decl_rename` / `enter_static_local_rename`, `g_forren_from/to`: growable stack.
* `MAX_FOR_SCOPES` tables `g_for_rename_*` and `walk_for` `fatal("too many for statements")`: growable.
* `AST_BLOCK_DECL_MAX`: growable now (deleted in S3); `mir_register_deferred_sizeof` silent skip at 256: fatal "too many
  pending sizeof" now (deleted in S4b).
Tests: `tests/tcapblk.c` generated by preprocessor repetition (no 5000-line source): e.g.
`#define R10(x) x x x x x x x x x x`, `R10(R10(R10(BLK)))` plus 30 more blocks for GK1; `X(n)` lists for 130 declarations in one
block and nested 3 x 50. Keep the function under the MIR analysis limit ("function too large": 8192 values) by using
tiny bodies. Row: `| Found probing capacity | Per-function tables for block declarations, scopes, renames and for statements no longer have fixed 1024/128/256 limits that silently dropped placeholders or aborted valid programs | [tcapblk.c](tests/tcapblk.c) |`.
Files: `dcc_mir_internal.h`, `dcc_mir.c`, `dcc.h`, `dcc_state.c`, `dcc_symbols.c`, `dcc_ast_build.c`, `dcc_ast_metadata.c`.
Dead code: the limits (and the silent-skip guards). Risks: memory; static arrays in `struct Mir` are re-initialised per function,
so growth must be reset there. Gates: SG; `DCC_MIR_CACHE_VERIFY=1` run on `tpromo`; ASan/UBSan compiler build (ownership);
fuzz frontend 1-34.

### B8. Remaining struct-value contexts (GS1 rest, GS2, GS4, GS5, GV4, GS6)

Group W7. Most of the struct-value work landed while this plan was written: `2a593ffb` (struct conditionals) and `9fe9f8e8`
(`ast_struct_value_expr_supported`, `ast_call_indirect_struct_value_supported`, `mir_lower_struct_value_address`, indirect
`MIR_CALL_AGGREGATE`, spilled-CFG emitter) cover conditionals, comma, assignment and function-pointer calls as arguments, member bases,
assignment sources, returns of conditionals and indirect calls, and init elements. Read both commits and `tests/tstrcond.c`,
`tests/tstrval.c` first; do not duplicate. This batch closes what a single-form probe matrix still found on `7318ea0d`
(`probeE`: 23 forms, each at function level `f` and with the operands declared in a nested block `n`; the `n` forms are late-binding
and belong to S7). Re-run the forms on the live tree before starting; keep only those that still fail.

Still failing at function level (function level `f`; same shapes in a nested block fail with `unsupported AST statement near '{'`):

```c
struct S { int32_t a, b; };  static int32_t take(struct S s) { return s.a * 10 + s.b; }
/* GS2: by-value argument from assignment / comma; return of comma / assignment (E1002 unsupported expression/return) */
r = take(arr[c] = a);   r = take((a = b));   r = take((c++, b));   /* in static struct S rt(..) */ return (a, b);   return x = a;
/* GS1 rest: discarded conditional statement */   c ? a : b;   (void)(c ? a : b);
/* GS4: discarded dereference / index of a struct */   *p;   arr[c];
/* GV4: struct as a variadic argument from a call or conditional */   vf(0, mk(1));   vf(0, c ? a : b);   /* static void vf(int32_t n, ...) */
/* GS5 (MIR emission is required, function level too): element copy of a call result */
struct m { int32_t a, b; };  static struct m mk(int32_t k) { struct m r; r.a = k; r.b = k + 1; return r; }
static int32_t g(void) { struct m a = mk(1), b = mk(2), *p = &b; struct m e[3] = { a, mk(5), *p }; return e[2].a + e[1].b; }
```

Also: GS6 (probe `p15-vatn`): conditional of two `va_arg` struct reads is accepted and gives wrong values for 1- and 2-byte structs in the
by-value-argument form (the `v = (n ? va_arg(...) : va_arg(...))` form and plain sizes were right in the small repros tried: reduce the
probe first: `probeB/p15-vatn.c` is the macro-generated original); and cm2n: `take(*(c ? p : q))` with block-local struct pointers prints
garbage (late binding: S7).

Root cause: the gate predicates for these consumers (`ast_call_arg_supported` for by-value and variadic struct arguments,
`ast_return_expr_supported`, `ast_dead_expr_supported` for statements, the initializer element check
`ast_capture_struct_value_element`) were not moved onto `ast_struct_value_expr_supported`; `*p` / `arr[c]` / conditional as a statement have
no lowering (a discarded aggregate needs no copy: evaluate the address expression for effect); an element copy of a call result has no
destination temporary path in `mir_capture_struct_element_copy`.
Fix (extend the gate predicate and lower in MIR once): route every consumer through `ast_struct_value_expr_supported` /
`mir_lower_struct_value_address` (call results into a frame temporary as `mir_lower_discarded_aggregate_call` does; comma left side for
effect; assignment value = the lhs address). Discarded aggregate statements lower the operand for effect only. Variadic struct arguments
use the same address-then-push path as named ones. Element copy of a call uses the aggregate call with the element address as the hidden
result pointer.
Files: `dcc_ast_classify.c`, `dcc_ast_support.c` (`ast_call_arg_supported`, `ast_call_struct_arg_supported`), `dcc_ast_stmt_classify.c`,
`dcc_ast_capture.c`, `dcc_mir.c`, `dcc_mir_spilled_cfg.c` only if a new push shape is needed.
Tests: extend `tests/tstrval.c` or add `tests/tstrval2.c` (function-level forms above x sizes 1, 2, 3, 4, 6, 8; no padding dependence); the
nested-block variants are added in S7. Row:
`| Found probing struct arguments | A struct value from a comma, assignment or conditional is accepted as a by-value or variadic argument, a returned value, a discarded statement and a local array initializer element (a call result) through the one struct-value predicate | [tstrval2.c](tests/tstrval2.c) |`.
Dead code: the remaining special-case struct predicates after migration. Risks: aggregate temporaries must not change frames of existing apps
(RG on `tstruct tdiscagg tstrcond tstrval`). Gates: SG; focus `tstruct tdiscagg tvastruc tstrcond tstrval tfuzzcl*`; fuzz BLK1, BLK2.


### S1. One local-declarator front end (refactor, no output change; D1, D2 groundwork)

Needs B1, B2, B3 merged (they edit the same declarator code). Not parallel with them.

Scope: collapse `parse_local_decl_after_type` (dcc_decl.c ~1459-1832), `scan_local_decl_after_type`
(dcc_func.c ~2767) and `scan_static_local_decl_after_type` (~3057), plus the file-scope-independent helpers they
call, into two functions with a result struct, so that scan, replay and (S2) bind cannot diverge.
Steps:
1. Gate RG baseline on the parent compiler (0.4). Keep the old three bodies temporarily as `*_legacy` in the working
   tree only (scaffold, never committed) and add an env check `DCC_DECL_CHECK=1` that runs both and compares every field
   of the resulting `Sym` (name, type, size, offset, array_len, elem_size, dims, is_vla, vla_size_offset, flags, const value,
   frame counters) and aborts on the first difference. Run it over the corpus and BLK1/BLK2/frontend windows until clean.
2. `struct LocalDeclResult` (dcc.h): source name, internal name (after block/for/static rename decision), final type
   (after narrowing), `total_elems/arrlen`, dims, `elem_size`, row geometry (B2), VLA flag, funcptr prototype, storage
   (auto, register, static + backing name, block extern, function declaration, folded constant + value, pruned), qualifiers,
   bytes, `narrowed_as_counter`. It replaces the hidden parser globals read by callers
   (`g_last_array_dims`, `g_last_array_dim_count`, `g_ptr_array_*`, `g_typedef_array_len`, `g_funcptr_decl_array_len`,
   `current_field_array_elem_size`, `g_vla_pending`).
3. `decl_resolve_declarator(int base, enum DeclMode mode, struct LocalDeclResult *out)` parses one declarator and decides.
   It is read-only with respect to frame, locals[], MIR and scope stacks; `try_const_fold_local` and the `try_narrow_*` /
   `local_name_used_ahead` look-aheads are called here and return decisions (the const-fold Sym is created by install, not
   resolve). `decl_install_local(const struct LocalDeclResult *, enum DeclMode)` does `add_local_alloc` / `add_block_extern_alias`,
   `copy_funcptr_prototype_to_sym`, array and VLA slots (`#vlasz`, `vla_scope_ensure_save_slot`, `capture_vla_save_sp`),
   `maybe_reserve_addr_cache_for_array`, `mir_note_declared_symbol/alias`, `emit_debug_variable`; scan mode keeps skipping the
   MIR and debug parts exactly as now. Static locals use `decl_install_static`.
4. The three callers become: loop over declarators { resolve; install; initializer handling }.
5. Delete the legacy bodies before committing.
Files: `dcc_decl.c`, `dcc_func.c`, `dcc.h`, new `dcc_declarator.c` (add to `src/dcc/CMakeLists.txt`, source map in
`dcc-project` skill and `src/dcc/README.md`), `dcc_expr.c`.
Tests: no new behaviour; unit check that `DCC_DECL_CHECK` is not compiled in. Gates: RG on the whole corpus (peep, nopeep, `-g`,
`-gline`), SG, MIR host tests, ASan/UBSan build; fuzz BLK1, BLK2, FLT, frontend 1-34.
Dead code: two of the three declarator bodies (~600 lines), the parser globals listed. Risks: medium (large pure refactor); the
narrowing look-aheads depend on lexer position and `SpecParseState`: call them from resolve at the same token position as today.

### S2. Bind block and for-init objects at the declaration (infrastructure + audit; no output change)

Needs S1. This is the decision-gate batch (section 3): it creates the bound records and proves they equal what
replay produces, with no consumer yet.
Steps:
1. Data: `struct AstBoundDecl { char source_name[64]; struct LocalDeclResult res; char internal_name[64]; struct Sym sym;
   /* arena clone, offset unset */ struct AstBoundDecl *next; }`; `DeclSpan.bindings` (token-level `DeclBinding`) becomes a list of
   these (dcc_ast_build.c ~1882-1916; keep `unsupported_for_storage`, `defines_tag`; the token recognisers A8 stay until S3).
2. `ast_bind_decl_span(const struct AstNode *decl)`: called where `ast_decl_span_bind_tags()` is called (block loop of
   `ast_build_compound_stmt`, `ast_build_for_stmt_scoped`; merge the two walks so base types/tags are parsed once). It seeks to the span
   (`ast_decl_span_seek`), runs `decl_resolve_declarator` for each declarator in `DeclMode BIND`, computes the internal name with a
   build-time mirror of the rename counters and pushes the record on a build scope stack
   (`ast_bound_scope_push/pop` with the block, for and switch-body nesting of the build; `ast_lookup_name(name)` innermost-first).
   Mirror, do not duplicate: share the name formatting helpers of `enter_block_decl_rename` / `enter_for_decl_rename` /
   `enter_static_local_rename` (dcc_symbols.c) and drive them from the build counters (`block_seq` and for-seq are consumed in
   source order by build, scan and replay: `ast_process_statement` saves and restores them around the build).
3. Speculative builds (`narrow_build_speculative_scope`, `SpecParseState`, the dead-code rebuild in `process_compound`, the trial parse
   in `ast_capture_struct_value_element`) may call `ast_bind_decl_span` re-entrantly: save/restore the bind scope stack depth with
   `SpecParseState`; no statistics, no diagnostics while speculative (`asm_suppress_depth`).
4. Audit (`DCC_BIND_AUDIT=1`, scaffold): in `decl_install_local` for a declarator that has a bound record, compare the live
   `LocalDeclResult` with the bound one (name, type, size, dims, elem_size, flags, vla, const value, prune decision) and fail with
   a message naming the source line and the first differing field. Run the audit over every corpus program and BLK1, BLK2, FLT and
   frontend windows (use `--keep` to retain programs); fix until clean.
Exit criteria (all must hold before S3): audit clean; RG identical (nothing consumes the records); the three decisions (narrowing,
const-fold, prune) reproduce at bind time; `DCC_BIND_STATS` unchanged. If narrowing cannot be reproduced at bind time, stop and
report with the failing shapes; do not add a repair.
Files: `dcc_ast_build.c`, `dcc_ast.h`, `dcc_ast_internal.h`, `dcc_declarator.c`, `dcc_symbols.c`, `dcc.h`, `dcc_func.c` (`SpecParseState`).
Tests: `scripts/tests/test_bind_audit.py` running the audit on `tests/tblk*.c` and the `tests/known-bugs` repros that compile.
Dead code: none yet. Risks: highest in the plan (re-entrancy, counter mirroring). Scaffold: the audit is removed in S8.

### S3a-c. Identifiers are bound when built; the AST-side guesses are deleted

Needs S2. Three commits (a, b, c), each gated by RG except where a diagnostic changes on purpose.

S3a (A1, A2, A5, A6, A9 partly): `ast_build_primary` TOK_ID resolves through `ast_lookup_name()`; sets `n->sym` to the bound Sym clone
(or the live Sym) and `n->type`; a name that is not bound, not an enumerator and not a callee `name(` is reported at once (precise
E0201/E0920; this fixes GL9, `und1`). Replace `ast_ident_symbol` by `n->sym` readers. MIR: `mir_ident_name` returns the bound internal name,
`mir_ident_symbol` returns `n->sym`; MIR object creation from a bound Sym with unset offset: audit `mir_get_object`,
`mir_object_eligible`, `mir_scalar_memory_location` and make `offset` a late field filled by `mir_note_declared_symbol` at replay and asserted
before emission. Delete: `AstNode.hidden_sym` (dcc_ast.h, dcc_ast.c init, build set), `AstNode.deferred_types`, `ast_types_deferred`,
`ast_expr_base_ident_unresolved` and its callers in `ast_expr_is_pointer_assignment_rhs`, the int default of
`ast_expr_type_for_sizeof` (becomes an assertion), `sz_deferred_ident_type` and its branches in dcc_ast_sizeof.c, the MIR hidden_sym branches
(`mir_ident_name`, `mir_ident_symbol`, ~2360), the AST side of `deferred_pointer_difference` (`mir_difference_operand_deferred`
stays until S4f).
S3b (A3, A4, A9, A10, A11): replace `ast_block_decl_hides/_is_array/_binding` and `ast_block_decls[]` by the bound scope; `ast_integer_by_form`,
`ast_lvalue_subscript_reversible`, `ast_reverse_subscript` decide by bound types (lvalue `i[a] = v` is lowered like `a[i] = v`; fixes GL3);
delete `ast_block_enum_decl_depth`, `ast_decl_span_declares_name` shadow tests (a bound scope decides whether an enumerator is shadowed; fixes GL5),
`AST_BLOCK_DECL_MAX`; delete the "touched means declared" validation exemption and `DeclSpan.touched/declared/names_overflow`;
for-init declarations are bound like block declarations (A11).
S3c (A7, A12, A13): `ast_call_result_type` has no int fallback for a bound callee, indirect calls take their prototype from the bound object
(`ast_indirect_call_proto_sym` reads `n->a->sym`; fixes GL1); member nodes carry the bound base type, so `ast_unique_field_by_name` is
reached only as an assertion (deleted in S4c); `peek_simple_unary_type` is deleted if `DCC_BIND_STATS` shows `peek_type` never decides (A7), else
its decision is replaced by the real rhs type.
Tests: promote the repros of GL1, GL2, GL3, GL5, GL9 only in S7 (they need S4 for the MIR half); here add unit and diagnostics tests for the
build-time errors: `tests/diagnostics/blk-undecl.c` (und1) with baseline.
Gates: RG for all corpus programs except the intended diagnostic (GL9); SG; focus FOCUS list; fuzz BLK1, BLK2, FLT, frontend 1-34.
Dead code: A1-A13 as listed in 2.1. Risks: MIR objects without offsets (above); `n->sym` NULL for non-identifier nodes in converted code.

### S4a-g. MIR stops repairing; M1-M11 deleted

Needs S3. Method for each sub-batch: (1) replace the repair body by a counter (`bind_stat`) and run `scripts/bind-stats.py` over the corpus and
all fuzz windows: the count must be 0 (if not, the listed apps show which shape the build still leaves unbound: fix the build, never the
repair); (2) delete the code; (3) RG. Order: a first, then any order (all edit the `mir_resolve_deferred_metadata` region: do them one at a time or in
two worktrees with care).
* S4a (M1, M2, M9): alias tables (`alias_source_names`, `alias_internal_names`, `alias_declaration_indices`, `mir_note_declared_alias`), the alias pass and
  retype loop at the start of `mir_resolve_deferred_metadata`, `mir_find_replayed_object`, `MirObject.bound_name`, `mir_named_type`, `mir.declared_*` tables used as
  a repair source, `declared_type_unstable`, the `#b` string tests (`strstr(name, "#b")` in `mir_find_object`, `mir_repair_overlapping_probe_home`, etc.).
  Name-keyed `#itmpN` handling stays only if still needed by inline temporaries (their type is per call site: carry it on the node).
* S4b (M3): `mir_register_deferred_sizeof`, `mir_resolve_deferred_sizeof`, `mir_deferred_sizeof_value`, `MIR_VLA_SIZE` flag 8, `MAX_DEFERRED_SIZEOF`,
  the call from `ast_process_expr_metadata`.
* S4c (M4, M10): `mir_try_resolve_deferred_member_address`, `mir_apply_resolved_member_metadata`, `mir_infer_indirect_pointee_types` (if only used for deferred members),
  the retry loop, the opaque rewrites (`MIR_COMPOUND_ADDRESS` flag 8, member), `memory_flags & 8` deferral marker, `ast_unique_field_by_name`.
* S4d (M5): `mir_repair_array_subscript`, `mir_repair_pointer_offset_scaling`, deferred index flags.
* S4e (M6): `mir_repair_operand_type`, `mir_operand_wider_than`, `mir_repair_deferred_conditional_phi`, `mir_repair_scoped_types`, `mir_insert_repair_widening`,
  `mir_refresh_unprototyped_argument_types` (keep the non-deferred argument conversion), `MirInsn.deferred_operand_types`. Largest sub-batch (~600 lines).
* S4f (M7): `mir_difference_operand_deferred`, `MirInsn.deferred_pointer_difference`, the repair block.
* S4g (M8): `deferred_incdec_type`, `deferred_conversion_type`, `mir_deferred_conversion_type`, `mir_deferred_bool_argument_type`, repairs.
Finally delete `mir_resolve_deferred_metadata` and its call in `dcc_mir_select.c` (~4618) and update the Doxygen headers/maps.
Gates per sub-batch: RG, SG, MIR host tests, ASan/UBSan (CFG/liveness untouched but ownership of tables changes), fuzz BLK1, BLK2, FLT.
Dead code: the whole of 2.2 except M11 (S5). Risks: a repair that is still hit by an unbound shape (that is the point of the counters).

### S5a-d. Pure gate; probes deleted; `find_sym` replaced by `n->sym`

Needs S3 (S4a for P3/M11).
* S5a: `ast_stmt_supported` `AST_FOR` and `AST_COMPOUND` stop replaying declarations: an `AST_DECL` child is gated by
  `unsupported_for_storage` and its bound records; later statements are gated with their bound syms. Delete P1, P2, `ast_support_cache_begin`
  calls inside them, `mir_neutralize_decl_probe_since`, `mir_neutralize_probe_since` (check the dead-code path in `process_compound` and
  `ast_stmt_supported`: no MIR is emitted by the gate any more), `mir_repair_overlapping_probe_home` (M11). Fixes GL6 (va_arg initializer
  evaluated at function entry); promote `f11-vptr` as `tests/tvaloop.c`.
* S5b: replace by-name lookups with the node's bound symbol in `dcc_ast_classify.c` (29), `dcc_ast_support.c` (35), `dcc_ast_stmt_classify.c` (22),
  `dcc_ast_capture.c`, `dcc_ast_metadata.c`, `dcc_ast_stmt_meta.c`: per file, mechanical; type predicates read `n->type`
  (G3: `ast_pointer_expr_type`, `ast_deref_lvalue_type`, `ast_member_base_type`, `ast_member_lvalue_type`, `ast_index_composite_elem_type`,
  `ast_struct_addr_expr_supported`, `ast_struct_return_call_assign_supported`, `ast_call_named_args_supported`).
* S5c: the same in `dcc_mir.c` (11 `find_sym`, 9 `find_local`, 29 `mir_ident_symbol` users).
* S5d: delete `asm_suppress_depth` brackets that only guard probes and the `ast_capture_struct_value_element` trial parse (classify the element by
  the bound type of its first operand instead).
Files/gates: as listed; RG after S5b-d (no output change), S5a changes output only for GL6 (promote the repro and its perf row);
fuzz BLK1, BLK2, frontend 1-34; debug-metadata gate (frame offsets and scopes must not move: probe replay used to intern objects early).
Dead code: P1, P2, P3, P7, P8, M11, G3's by-name branches. Risks: predicates that accepted a shape only because the probe made the symbol
visible; the focus apps and fuzz windows are the guard.

### S6. Replay adopts bindings; initializers built at bind time (optional, go/no-go)

Needs S5. Go only if `DCC_BIND_STATS` shows replay's remaining roles are frame allocation, initializer capture, VLA allocation and debug events.
Steps: (1) `AST_DECL` carries the initializer expression ASTs built at bind time (`g_ast_init_arena` replaced by the statement arena); (2) `mir_lower_stmt(AST_DECL)`
emits the initializer MIR in place (no `MIR_DECL_PLACEHOLDER`, no `mir_begin/end_declaration` splice, no `declaration_*` tables); (3) the metadata
walk calls a small `ast_install_decl()` that only allocates and emits debug events (source order preserved: RG); (4) delete the second declarator
parse, `ast_replay_decl_span` for objects, `ast_scan_decl_span`'s declarator path, `try_scan_inline_local_decl`, the tag-depth bias helpers
(`enter_for_init_tags`, `exit_for_init_tags`, `leave_for_tags`) and the enum scope duplication of B6.
Gates: RG including `-g` `.DBG` identity, SG, MIR host tests, ASan/UBSan, all fuzz windows. Stop rule: if RG shows any unavoidable frame reorder, stop at S5
and record why. Dead code: D3, P4-P6. Risks: highest runtime risk (initializer evaluation order, VLA bounds, static data).

### S7. Close the late-binding gaps and promote their repros

Needs S3, S4, S5, B5 (and B8 for the struct forms). For each gap: confirm the parked repro now passes in peep, nopeep and strict, promote to
`tests/`, add the perf row, add the compiler-bugs.md row, run the gate.

| Gap | Repro (park it in `tests/known-bugs` first, 0.6) | Closed by | Test | Row text |
|---|---|---|---|---|
| GL1 | `{ int32_t (*tab[2])(int32_t) = {twice, neg}; printf("%ld", (long)tab[1](base)); }` and block struct/array/pointer-to-struct function-pointer members (C f08) | S3c | `tblkfptr.c` | `| Found probing calls | A call through a function-pointer array or struct member declared in a nested block was typed int and lost the high word; the call takes its prototype from the bound object | [tblkfptr.c](tests/tblkfptr.c) |` |
| GL2 | f12-sarr, f20-shmm (`(*pp)->b` with a later tag sharing `a`/`b`), f74-anon (anonymous member `x` vs outer `x`) | S3c + S4c | `tblkmemb.c` | `| Found probing members | A member name shared by two tags (one declared later or deeper) or by an anonymous member and an outer variable is resolved from the bound base type, not by name | [tblkmemb.c](tests/tblkmemb.c) |` |
| GL3 | `{ int32_t *a = g; int8_t i = 1; i[a] = 7; }` | S3b | `tblkrsub.c` | `| Found probing subscripts | i[a] stores with both operands block-local were declined; the operand order is decided from bound types | [tblkrsub.c](tests/tblkrsub.c) |` |
| GL4 | f78-stif, f92-swst, f92-ifst | S4a | `tblkstat.c` | `| Found probing statics | Same-named block statics of different type in sibling switch cases or if arms shared one type, and a block static modified under an if failed to compile; every static is bound to its own object | [tblkstat.c](tests/tblkstat.c) |` |
| GL5 | f06-enm (`enum L {P=-3,S=14}; int arr[3]={P,S,1}; printf("%d",S);`) | S3b | `tblkenm2.c` | `| Found probing enumerators | A block enumerator used in an initializer and an argument was lowered as a memory symbol | [tblkenm2.c](tests/tblkenm2.c) |` |
| GL6 | f11-vptr | S5a | `tvaloop.c` | `| Found probing va_arg | An initializer with side effects in a loop arm (int *s = va_arg(ap, int *);) ran once at function entry from the support probe | [tvaloop.c](tests/tvaloop.c) |` |
| GL7 | f18-d, f18-mir3, f04-vasw, v46-1/2/3/4 (struct `*p = va_arg(...)`, `arr[i] = va_arg(...)` in a nested block for sizes 1,2,3,4; switch-scoped declaration) | S3 + B5 | `tvablk.c` | `| Found probing va_arg | Struct va_arg stored through a block-local pointer or element, or declared in a switch case, used an int-sized store or a 2-byte pointer for small structs | [tvablk.c](tests/tvablk.c) |` |
| GL8 | f19-vblk, f73-vnst, f25 (block-local `va_list` with `va_start`/`va_arg`/helper call) | B5 + S3 | `tvablk.c` | `| Found probing va_arg | A va_list declared in a nested block works with va_start, va_arg, va_end and va_copy | [tvablk.c](tests/tvablk.c) |` |
| GL9 | und1 (diagnostic) | S3a | diagnostics test | `| Found probing diagnostics | An undeclared identifier next to a declaration that mentions its name is reported as undeclared, not as an unsupported statement | [blk-undecl.c](tests/diagnostics/blk-undecl.c) |` |
| GD1 block | f14-pa2d, p87-p89 forms (for-init, if, switch, while bodies), `m[n][3]` VLA row pointer (p52) | S3 on top of B2 | `tptarow.c` (extend) | extend the B2 row |
| GS1/GS5 block | probeE `ct1n ct2n ct3n ct6n ct7n as1n as2n cm1n st8n st9n el1n va1n va2n rt2n`, `cm2n` (WRONG-OUTPUT: `take(*(c ? p : q))` with block-local pointers), B f44-tern f41-nblk f57-ifrm p40 p42 p43 p44 (struct `?:`, assignment, comma and element copies with nested-block operands) | S3 on top of B8 | `tstrblk.c` | `| Found probing struct arguments | Struct values (conditional, comma, assignment, pointer conditional dereference, element copy) whose operands are nested-block locals are bound at build and lowered like the function-level forms; `take(*(c ? p : q))` with block-local pointers no longer reads the wrong struct | [tstrblk.c](tests/tstrblk.c) |` |

Also here: re-run every repro of Appendix A (peep, nopeep, strict) on the final build; the "what passes today" families (A.2) must all still pass.
Gates: SG, fuzz all windows once, FOCUS apps. Dead code: none new.

### S8. Remove scaffolding, finish documentation, final gates

Delete `bind_stat` and its calls, `scripts/bind-stats.py` (or keep it as a documented dev tool if it is useful and cheap), `DCC_BIND_AUDIT`,
`DCC_DECL_CHECK` leftovers, temporary assertions that duplicate verifier checks. Update: `src/dcc/README.md` (pipeline: declarations bound when built,
no deferred repair, "Local declarations remain captured lexer spans" paragraph), `dcc_ast.h` module map, `dcc_mir_internal.h` module map,
`.github/skills/dcc-project/SKILL.md` and `.github/skills/mir-migration/SKILL.md` (add the rule "no deferred repair: bind at build"; remove
`mir_resolve_deferred_metadata` from the architecture table), `docs/docs/en/appendix/00-architecture.md`, `docs/docs/en/01-c-conformance.md` (va_copy,
for-init tag declarations, pointer-to-array), `CHANGELOG.md`, compiler-bugs.md summary. Final gates: SG, both strict full+extended runs, MIR host tests,
ASan/UBSan, debug-host ctest, `scripts/mir-migration-census.py --compare` before/after with `--fail-on-regression`, all fuzz windows twice (stop rule), `git diff --check`.

### B9. Non-binding gaps (optional; record, do not mix into the series)

X1 pointer-to-VLA types and `typedef T A[n]` (E0401: variably modified types; documented partly: decide implement or document), X2 flexible array member
declaration (`struct F { int32_t n; int32_t a[]; };` E0401; docs only exclude its initialisation), X3 hexadecimal floating constants (`0x1.8p1f`), X4 universal
character names (error in character constants; silently wrong value in strings: `strlen("\u0040BC")` is 7), X5 `_Generic` (documented unsupported), X6 variable inner
VLA dimension (documented). Each is a lexer or declaration-parser feature with no AST-binding component; file separately.

---------------------------------------------------------------------------
## 5. Dependencies, parallelism and dead-code ledger

### 5.1 Dependency list

* B0 -> everything (parent compiler and counters).
* B1 -> B2 (same worktree: `dcc_decl.c`/`dcc_func.c` declarator code), B1/B2/B3 -> S1 (S1 refactors the code they change).
* B3 -> B4 (the extent function is shared; either order if B4 copies nothing).
* B5 independent of B1-B4, B6, B7. B5 -> S7 (GL7/GL8). B5 shares `ast_call_arg_supported` with B8: merge B8 after B5 or resolve once.
* B8 -> S7 (block forms).
* B7 independent; do it before S2 (tables sized for pending spans).
* S1 -> S2 -> S3a -> S3b -> S3c; S3 -> S4a -> S4b..S4g; S3 -> S5a..S5d (P3 deletion needs S4a); S5 -> S6 (optional); S3, S4, S5, B5, B8 -> S7 -> S8.
* S4b..S4g are mutually independent; S5b/S5c are independent per file.

### 5.2 Worktree schedule (`git worktree add ../dcc-<batch> -b <batch> <base>`; each has its own `build/` and `w-*` parents)

| Wave | Worktrees (parallel) | Merge when |
|---|---|---|
| 0 | B0 | gates pass |
| 1 | W1: B1 then B2; W2: B3; W3: B4; W4: B5; W5: B6; W6: B7; W7: B8) | each passes SG; merge in any order, rebase before the gate (hunks overlap only in `dcc_ast_classify.c`, `dcc_ast_support.c`, `dcc_mir.c` between B5, B8 and B2) |
| 2 | S1 (alone) | RG identical |
| 3 | S2 (alone) | audit clean |
| 4 | S3a, S3b, S3c sequentially | RG identical (diagnostics aside) |
| 5 | W-a: S4a then S4b..S4g one by one; W-b: S5a (after S4a), then S5b (per file), S5c | RG; avoid two worktrees editing `mir_resolve_deferred_metadata` simultaneously |
| 6 | S6 (optional) | RG incl. `.DBG` |
| 7 | S7, S8 | final gates |

### 5.2a Parallel execution mode

The plan is executed by an orchestrator plus parallel workers in git worktrees: see
`orchestrator-prompt.md` (orchestrator), `worker-template.md` (worker brief), `reviewer-template.md` (hunt review)
and the tools in `scripts/orchestration/` (gates run under a machine-wide lock; see its `README.md`). Workers keep
repros outside the repo (`$DCC_ORCH_HOME/probe/<batch>/`) instead of parking them in `tests/known-bugs`, and
progress is recorded in `$DCC_ORCH_HOME/progress.md`, which is not in the repository. The stage to run next is
described in `next-stage-prompt.md`.

### 5.3 Files and gates per batch (summary)

| Batch | Main files | Extra gate beyond SG | Fuzz windows |
|---|---|---|---|
| B0 | dcc_diag_emit.c dcc.h dcc_state.c dcc_ast_build.c dcc_mir.c scripts/bind-stats.py | RG | corpus stats only |
| B1 | dcc_decl.c dcc_func.c dcc_ast_build.c dcc_symbols.c dcc_data.c | focus tblk* tstatshd tfpwidx | frontend 1-34, BLK1 |
| B2 | dcc_ast.h dcc_ast_build.c dcc_ast_sizeof.c dcc_ast_classify.c dcc_mir.c | focus tszmdim a1 tblkcopy | BLK1, BLK2 |
| B3 | dcc_expr.c dcc_decl.c dcc_func.c dcc_mir.c | focus tstruct tvapinit tanonagg | frontend 1-34, BLK1 |
| B4 | dcc_ast_build.c dcc_ast_metadata.c dcc_ast_sizeof.c dcc_mir.c | RG offset review, tdbgin | BLK1, frontend 1-34 |
| B5 | stdarg.h dcc_ast.h dcc_ast_*.c dcc_mir.c docs | focus va apps, node-kind walker unit check | BLK1, frontend 1-34 |
| B6 | dcc_ast_stmt_classify.c dcc_ast_metadata.c dcc_ast_stmt_meta.c dcc_diag_emit.c | focus tvastruc tblkdtag | frontend 1-34, BLK1 |
| B7 | dcc_mir_internal.h dcc_mir.c dcc_symbols.c dcc.h | ASan/UBSan, DCC_MIR_CACHE_VERIFY | frontend 1-34 |
| B8 | dcc_ast_classify.c dcc_ast_support.c dcc_ast_stmt_classify.c dcc_ast_capture.c dcc_mir.c | RG on tstruct tdiscagg tstrcond tstrval | BLK1, BLK2 |
| S1 | dcc_decl.c dcc_func.c dcc_declarator.c dcc.h | RG, MIR host tests, ASan/UBSan | BLK1, BLK2, FLT, frontend |
| S2 | dcc_ast_build.c dcc_ast.h dcc_declarator.c dcc_symbols.c | RG + audit clean | BLK1, BLK2, FLT, frontend (audit on) |
| S3a-c | dcc_ast_build.c dcc_ast_sizeof.c dcc_ast_classify.c dcc_expr.c dcc_mir.c | RG (diagnostics aside), FOCUS | BLK1, BLK2, FLT, frontend |
| S4a-g | dcc_mir.c dcc_mir_internal.h dcc_mir_select.c | RG, MIR host tests, ASan/UBSan, counters 0 | BLK1, BLK2, FLT |
| S5a-d | dcc_ast_stmt_classify.c dcc_ast_classify.c dcc_ast_support.c dcc_ast_capture.c dcc_mir.c | RG (S5a: GL6 only), debug-host ctest | BLK1, BLK2, frontend |
| S6 | dcc_ast_build.c dcc_ast_metadata.c dcc_ast_stmt_meta.c dcc_mir.c dcc_decl.c | RG incl. .DBG, MIR host tests, ASan/UBSan | all windows |
| S7 | tests, compiler-bugs.md | all repros peep/nopeep/strict | all windows once |
| S8 | docs, skills, scaffolding | final gates | all windows twice |

### 5.4 Dead-code ledger (what each batch lets you delete)

B1: block `skip_prototype_function_suffix` calls, A12 int fallback for declared callees. B2: by-symbol row recovery. B5: G1, G2 (five va predicates + MIR special cases).
B7: fixed tables and silent-skip guards. B8: aggregate special-case predicates. S1: two declarator copies and parser globals. S3: A1-A13 (`hidden_sym`,
`deferred_types`, `ast_types_deferred`, `ast_expr_base_ident_unresolved`, `ast_integer_by_form`, reversible-subscript helpers, `sz_deferred_ident_type`, `peek_*`,
block-decl token tables, validation exemption, `AST_BLOCK_DECL_MAX`). S4: M1-M10 and `mir_resolve_deferred_metadata`. S5: P1-P3, P7, P8, M11 and the by-name
lookups of G3. S6: D3, P4-P6. S8: all scaffolds.

### 5.5 Reading order for an executing session

Read 0 and 1 once; then only the batch and the rows of section 2 and Appendix A it names. Before touching a file, read its Doxygen `@par Boundary`
header and the `git log -5 -- <file>`; the commits with these subjects explain the mechanisms this plan removes: "Fix six compiler bugs from clang-oracle fuzzing and two generator faults" (27121467), "Fix three deferred-typing bugs for nested-block tags and enumerators", "Bind nested-block tags while the AST is built; drop deferred sizeof(type)", "Scope struct/union tags defined in a for-init to the for statement", "Lower struct va_arg, struct-valued initializer elements and for-init enums in the AST path", "Support struct-valued conditionals bound at AST build", "Bind comma, assignment and function-pointer struct values at AST build" (`git log --grep`).

---------------------------------------------------------------------------
## Appendix A. Probe matrix and gap register

### A.1 Method

About 260 probe programs (plus about 100 reduced repros and controls) were
written in three families, run against the frozen build of `5c9ff04f` (=`58a625a4`)
with the oracle harness in peep, nopeep and strict-MIR mode
(`DCC_MIR_REQUIRE_COMPLETE=1 DCC_MIR_REQUIRE_EMIT=1 DCC_MIR_COVERAGE=1`), and
classified: CORRECT, WRONG-OUTPUT, COMPILE-FAIL (a dcc diagnostic),
LINK-FAIL (unresolved symbol), MIR-REQUIRED (`MIR emission is required` or the
generic `DCC-E1002 unsupported AST statement`, which is the same decline seen
one stage earlier). Result: peep, nopeep and strict gave the same class for
every probe; no probe that passed by default failed or went opaque under strict
mode. 83 of 260 probes were not CORRECT (32%). All 190 failing probe files were then
re-run on a frozen build of `7318ea0d`: 146 kept their class; the changes are the
struct-value fixes of `2a593ffb`/`9fe9f8e8` (B probes p32 p33 p34 p16, reduced f32 f33 f34 f34b f34c
f35b; C probes p09 f02 f03 f04: now CORRECT) and one regression-shaped change
(B p15-vatn: a struct `?:` of two `va_arg` reads was declined, now accepted and wrong for 1- and
2-byte structs in the by-value-argument form; not reduced, see B8). Tables A.2 and A.3 are
the current (7318ea0d) state where that differs. Capacity cliffs (section 2.7) were
probed with generated programs; an extra single-form struct matrix (23 forms x function level and
nested block, `probeE`) was run on `7318ea0d` and is summarised in B8. The probe sources are not part of this plan
(they stay in the planning session folder, outside the repo: `~/.copilot/session-state/da2f9819-33ea-4659-8058-420ef8ba998e/files/probe{A,B,C,D,E}` with
`results.tsv`); each batch carries the reduced repros it needs and parks them as
`tests/known-bugs/` entries (0.6).

### A.2 Matrix by family (probe counts; ids are in the `p..`/`v46-..` series of each family)

| Family | n | CORRECT | WRONG-OUTPUT | COMPILE-FAIL | LINK-FAIL | MIR-REQUIRED | Gaps |
|---|---|---|---|---|---|---|---|
| A decl (nested blocks, if/else/switch/while/do/for bodies, types, tags, ptr-to-array, fn pointers) | 21 | 15 | p13 p86 p87 p89 | - | - | p12 p14 | GL1 GL2 GD1 GD2 |
| A shadowing at every level | 14 | 12 | - | - | - | p20 p22 | GL2 GL3 |
| A for-init (objects, tags, enums, nested) | 13 | 10 | p88 | p41 p42 | - | - | GF1 GF2 GD1 |
| A VLA (blocks, shadow, sizeof, goto/break out, switch) | 14 | 12 | p52 | p58 | - | - | GD1 X1 |
| A compound literals | 16 | 6 | p72 | p61 p63 p64 p65 p67 p68 | - | p70 p74 p75 | GD5 GD9 GD10 GD11 GL2 |
| A statics in blocks | 11 | 8 | - | p84 p90 | - | p78 | GD3 GL4 |
| A mixed (switch + VLA + static + shadow) | 3 | 2 | p92 | - | - | - | GL4 |
| B va_arg (struct values, cursors, contexts) | 31 | 17 | p04 v46-1 v46-2 v46-4 p15 | p05 p06 p07 p10 p11 p20 | - | p09 p18 v46-3 | GL7 GV1 GV2 GV3 GV4 GL8 GS6 |
| B struct values in expressions | 25 | 16 | - | p30 p31 p35 p37 p40 p42 p43 p44 p45 | - | - | GS1-GS5 (7318ea0d state; at 5c9ff04f: 13 CORRECT, p32 p33 p34 also failed) |
| B initializer forms | 18 | 12 | p59 p61 | p53b p60 p63 | - | p57 | GD5 GD6 GD7 GD8 GS5 |
| B va builtins and helpers | 5 | 4 | - | - | - | p73 | GL8 |
| C expression statements | 9 | 9 | - | - | - | - | - (p09 fixed by 9fe9f8e8; GS4 forms remain in B) |
| C scalar initializers | 12 | 10 | - | - | p20 | p19 | GD3 GL5 |
| C returns | 5 | 5 | - | - | - | - | - |
| C calls | 10 | 7 | p29 p44 | p87 | - | - | GL1 GD4 |
| C calls + va | 1 | 0 | p28 | - | - | - | GL6 |
| C va | 16 | 4 | p34 p36 p38 p39 p40 | p53 p54 p55 p56 | p57 p65 | p60 | GL6 GV1 GV2 GL8 |
| C builtins | 5 | 4 | - | p64 (_Generic, documented) | - | - | X |
| C C99 features | 6 | 4 | p84 | p83 | - | - | X |
| C operator matrix (8 types x all operators, nested block operands) | 16 | 16 | - | - | - | - | - |
| C control flow (goto/labels/switch/Duff/loops with declarations) | 8 | 8 | - | - | - | - | - |
| Capacity (generated) | 16 | see 2.7 | - | C2 C4 | - | C1 | GK1-GK4 |
| Diagnostics (und1: masked undeclared identifier; impl1: implicit call) | 2 | impl1 | - | und1 (generic E1002) | - | - | GL9 |

What passes today, and must keep passing (these are regression guards for
S2-S6; a batch may not make any of them fail): shadowing chains across
file/param/function/block/for-init/switch/while with type changes, signed and
unsigned comparisons, pointer difference and arithmetic through shadowed
pointers, `i[a]`/`a[i]` rvalue and `a[i] op= v` lvalue, `++/--`, compound
assignment, `?:` with mixed types, `_Bool` conversion of shadowed 32-bit values,
variadic/prototyped/K&R arguments, `return`, `switch` controlling expressions,
`sizeof`, address-of/deref; for-init objects, tags and enums (non-nested);
VLAs with a variable outermost dimension in blocks, loops, switch cases and
`goto`/`break`/`continue`/`return` out of their scope; scalar and sized-array
compound literals; same-named statics in plain sibling blocks; struct values in
declaration initialisers, by-value arguments from variables, `va_arg(ap, S)` as
statement/declaration/assignment/member base/argument for a plain `va_list`
variable at function level; the whole operator matrix on nested-block operands;
goto into/out of blocks, Duff's device. These families, plus `tests/tblk*.c`,
are the S-batch regression corpus.

### A.3 Every non-CORRECT probe, by gap

Root-cause inventory ids (section 2) of the late-binding gaps: GL1 = A12 (+A1-A3: the callee object is unbound), GL2 = A13 + M4,
GL3 = A4 + A3, GL4 = M1/M2 (alias rewrite by instruction range) + A11, GL5 = A10 (token-based shadow test), GL6 = P3
(probe MIR kept: `MIR_VA_ARG` is not recognised as a side effect), GL7 = A1-A3 + G2, GL8 = G1 + A1 (cursor symbol not visible),
GL9 = A9, GD1 block scope = A3 (`is_array` token guess) + M5. Declaration gaps (GD*) and for-init gaps (GF*) are missing
bindings in the declaration front end (D1, D3, P4), not repairs; builtin gaps (GV*) are G1/G2.

Gap ids used by the batches. "Fix" says how the gap is closed (bind at build =
S-series; extend gate = predicate change; lower in MIR = new/changed lowering).

| Gap | Probes (class) | Summary | Fix class | Batch |
|---|---|---|---|---|
| GD1 | A p52 p86 p87 p88 p89 (W) | `T (*q)[N]`: `sizeof *q` is 4 instead of 12 even at function scope; row stride wrong in nested blocks and for-init/if/switch/while bodies; same for `m[n][3]` VLA rows | bind at build: declarator keeps the row type; block case also needs S3 | B2 (function scope), S7 (block scope) |
| GD2 | A p14 (decline) | `row - m[0]` with `int16_t (*row)[2]` over a 3-D array: `unsupported expression statement` | extend gate + MIR pointer-difference over array rows | B2 |
| GD3 | A p84 p90 (CF), C p20 (LINK `_Q`), C f05 (CF E1003) | `static T (*tab[2])(...) = {...}` and `static fp_t q = fn;` at function scope or in blocks: `E0201 undeclared identifier`, `E1003 malformed statement`, or no storage emitted (link failure) | declarator front end (static path lacks function-pointer declarators) | B1 |
| GD4 | C p44 p87 f13 f14 g06 g07 f21 f23 g04 (W, CF) | a function declared inside a block (`{ int32_t g(int32_t,int8_t); ... }`, also `extern`, also at function top level) is skipped lexically and never bound: the call is typed int (result truncated to 16 bits, float result 0) or, for struct/pointer returns, the block is declined | bind at the declaration: register a function symbol | B1 |
| GD5 | A p61 p63 p64 p65 p67 p68; B p53b p60 p63; C f01 (CF E0904) | omitted-dimension initializer counting cannot see designators (`int a[]={[3]=1}`, `struct m a[]={[2]={..}}`), 2-D `g[][2]={{..},..}` in a local, or `(T[]){...}` compound literals: `too many initializer elements` | extend counting in `count_omitted_array_initializer_*` | B3 (arrays), B4 (compound literals) |
| GD6 | B p59 (W) | local `char t[2][4] = {"ab","cd"}` is garbage | initializer lowering | B3 |
| GD7 | B p61 (W) | bit-field member initialised from a non-constant expression (`{ i + 1, 2, 7 }`) loses the value | initializer lowering | B3 |
| GD8 | B f52b-ids (CF E1107) | `.two = { [1].b = 8, [0].a = 3 }` nested designators in a struct initializer | designator parser | B3 |
| GD9 | A p70 p75 f70 f75, C f27 (M) | `sizeof((int32_t){1})`, `sizeof((int16_t[3]){..})` | bind type of the literal node; constant-fold sizeof | B4 |
| GD10 | A p72 f72 (W) | `sum((struct S){ first((int32_t[2]){1,2}), 4 })` inside a block: expected 7, got garbage (inner array literal storage) | compound-literal storage allocation order | B4 |
| GD11 | A f20-cpl (W) | `struct A **p = &(struct A *){ &a }; (*p)->m2` prints 0 (function scope too) | compound literal of pointer type as address-taken object | B4 |
| GD12 | C f12 (CF) | `(*garr())[2]` where `garr` returns pointer-to-array: `unsupported initializer expression` | extend gate/lowering for row pointers | B2 |
| GL1 | A p13 f13 (W), C p29 f08 (W) | call through a nested-block array of function pointers or a block-local struct member returns `int` (-70000 prints -4464); same shapes with top-level locals are correct | bind at build | S7 (needs S3) |
| GL2 | A p12 p20 p74 f12 f20-shmm f74-anon (M) | members whose name is shared by two tags (one declared later or deeper) or by an anonymous member and an outer variable: opaque `member`, `MIR emission is required` | bind at build (A13) | S7 (needs S3) |
| GL3 | A p22 f22-isub (decline) | `i[a] = 7;` with both `a` and `i` nested-block locals: `unsupported AST statement` | bind at build (A4) | S7 |
| GL4 | A p78 f78-stif (M), A p92 f92-swst f92-ifst (W) | block static modified under `if` then read: `MIR emission is required`; two same-named block statics of different type in sibling `switch` cases / `if` arms: the second type is applied to the first (100001 prints 34465) | bind at build (M1/M2 alias by instruction range fails) | S7 (needs S4a) |
| GL5 | C p19 f06 (M) | `{ enum L {P=-3, S=14}; int arr[3]={P,S,1}; printf("%d",S); }`: enumerator needs both uses to fail; lowered as a memory symbol | bind (A10) | S7 |
| GL6 | C p28 p34 p36 p38-p40 f11 g02 g03 (W) | `int *s = va_arg(ap, int *);` declared in a loop arm: the cursor advances at function entry (probe copy kept by `mir_neutralize_decl_probe_since`; MIR `vaarg` appears before the loop) | delete the probe (P3) | S5 |
| GL7 | B p04 f04-vasw f18-d f18-vast v46-1/2/4 (W), v46-3 f18-mir3 p18-vast (M) | in a nested block `*p = va_arg(ap, struct D)`, `arr[i] = va_arg(...)` for 1/2/4-byte structs store int-sized (3 -> -272); 3-byte struct: selector fails; a `switch`-scoped `struct A w = va_arg(...)` for a 1-byte struct passes a 2-byte pointer | bind at build + typed va node | S7 (needs S3, B5) |
| GL8 | C p60 p65 f19 f20 f25 (M, LINK `___VA_`), B p73 p09 f73-vnst (M) | block-local `va_list`: `va_start` stays an opaque call to `__va_start` | typed va nodes with bound cursor | B5 + S7 |
| GL9 | und1 (CF) | `{ { zz = 5; } { int zz = 2; } }` reports generic E1002 instead of an undeclared-identifier error | bind at build (A9) | S3 |
| GF1 | A p41 f41-etag f41-stag (CF) | `for (enum {P,Q}; ...)`, `for (struct t {int16_t a;}; ...)` (clang accepts as an extension): `unsupported for statement` | extend gate | B6 |
| GF2 | A p42 f42-nfor (CF E0520) | `for (enum {A=1,B} e=A;...) { for (enum {A=10,B=20} f=A;...) }`: `duplicate enum constant` raised at replay (`walk_for` and the gate probe never set `enum_scope_base`) | scope the replay like the build | B6 |
| GV1 | B p05 p06 p07 p10 p11 p20 f05 f06 f07 f10 f15 f20; C p53-p56 f15-f17 (CF) | `va_start/va_arg/va_end` with cursor `*q`, `s.ap`, `aps[i]`, `pc->ap` (`unsupported expression statement near '__va_start'`) | typed va nodes with lvalue cursor | B5 |
| GV2 | B f09-vacp (LINK) C p57 f18 (LINK `_VA_CO`) | `va_copy` is not defined in `stdarg.h`; the call is accepted as implicit and fails at link | `#define va_copy` + typed node | B5 |
| GV3 | B f20-vapt (CF), C f10 (CF) | `(void)va_arg(ap, struct S)`, `va_arg(ap, struct S *)->b`, `*va_arg(ap, struct S *)`, `t += *va_arg(ap, const char *)` inside `for` | typed va node as an rvalue everywhere | B5 |
| GV4 | B p11 f01-vcal, probeE va1/va2 (CF) | struct from a call or conditional passed as a variadic argument: `unsupported expression statement near 'f'` (function level and nested block) | extend `ast_call_arg_supported` for variadic struct args | B5/B8 |
| GS1 | B p37 f37 (function level `c ? a : b;` statement and `(void)(c ? a : b);` only); B p40 p42 p43 p44 p45 f41-nblk f44-tern, probeE ct1n ct2n ct3n ct6n ct7n (nested-block operands: CF `unsupported AST statement near '{'`); probeE cm2n (WRONG-OUTPUT: `take(*(c ? p : q))` with block-local struct pointers prints garbage) | struct conditionals: accepted at function level since 2a593ffb for argument, member base, assignment, return, init element; still declined as a discarded statement, and every form with nested-block operands (late binding) | discarded statement: B8; block forms: S7; cm2n miscompile: S7 | B8, S7 |
| GS2 | B p30 p31 f30 f31, probeE as1 as2 cm1 rt2 rt3 (function level CF; the `n` forms are the same shapes with block operands) | `take(arr[c] = a)`, `take((a = b))`, `take((c++, b))` as by-value arguments; `return (a, b);`, `return x = a;` (comma, assignment as value in member base and statement forms are fixed since 9fe9f8e8) | gate + MIR lowering of aggregate values (extend `ast_struct_value_expr_supported` consumers) | B8 |
| GS3 | B p34 f34-fpcl f34b-fp f34c (fixed by 9fe9f8e8) | struct-returning call through a function pointer | done | - |
| GS4 | B p35 f35 f35-xstm, probeE st8 st9 (CF) | struct expression statements `*p;`, `arr[c];` (the comma/call forms `(a, mk(cnt++));`, `3, mk();`, `s = (cnt++, mk());` are fixed since 9fe9f8e8) | discarded aggregate value lowering | B8 |
| GS5 | B p57 f57-ifrm, probeE el1 (M, function level and nested block) | `struct m e[3] = { a, mk(5), *p };`: element copy of a call result in a local struct array initializer (`{ a, b }` with plain values works) | aggregate element copy of a call result | B8 |
| GS6 | B p15-vatn (WRONG-OUTPUT, not reduced) | struct `?:` whose arms are `va_arg` struct reads (assignment form and by-value argument form, all struct kinds in the probe): wrong values for the 1- and 2-byte kinds in the argument form; declined before 2a593ffb, accepted and miscompiled now | reduce first; the typed `AST_VA_ARG` of B5 gives each arm a defined effect | B5 + B8 |
| GK1-GK4 | capacity | section 2.7 | dynamic tables / fail loudly | B7 |
| X1-X6 | recorded only | pointer-to-VLA type `T (*p)[n]` and `typedef T A[n]` (E0401); flexible array member declaration (E0401; docs only exclude its initialisation); hex float literal `0x1.8p1f`; UCN in character constants (error) and in strings (silently wrong: `strlen("\u0040BC")` is 7); `_Generic` (documented unsupported); variable inner VLA dimension (documented) | not binding gaps; decide separately, see B9 | - |
