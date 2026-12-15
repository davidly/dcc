# S3p1 final report (batch S3p1 + S3p2), head f66c3600 on bind/s3p1 (rework 3 on top of 190d5402; parent dfc5696d)

## Rework 3 after cr-s3p1 (blockers: the record-only replay leaked the string pool and the `_Z%04d` numbering)
Both reported leaks (`blocking4_string_pool.c`: `ld hl,S0` became `S1`; `blocking5_asmname.c`: `_Z0002` became `_Z0001`)
are fixed, and the class is closed with ONE restore point instead of one more patch: `replay_save`/`replay_restore` in
`dcc_ast_stmt_meta.c` (the comment above them is the rule: a new piece of parser state the walk can reach is added there).
It restores, in this order of ownership:
- `ParserState` (new shared struct in dcc_ast_bind_audit.c, used by `ast_bind_begin/end` too and by the replay through
  `ast_parser_state_save/restore`): `g_decl`, pass/nulabels/error counters (`g_diag_error_count`), suppress depth,
  token-suffix flags, array dims, funcptr/ptr-array/VLA/typedef/prototype scratch, the anon-struct counter, frame.
- `ScopeTables` (dcc_symbols.c): `block_scope_ids`, rename counts, typedef/enum scope bases, `g_scope_watermark`,
  `g_vla_scope_off`.
- `IdentCountsSave` (dcc_func.c): `g_ident_counts`, `g_ident_count_n`.
- `SymTablesSave` (dcc_symbols.c): `globals[0..nglobals)` including DEEP copies of every `init_labels`/`init_sizes`
  buffer (an initializer parse reallocs them), `locals[0..nlocals)`; globals added by the walk are dropped and their
  initializer buffers freed.
- strings: `drop_strings_from` frees `strings[]` added by the walk and clears `string_wide/string_len`; `nasm_names`;
  `label_id`, `current_function_has_call/vla`, `nenum_consts`, `enum_scope_base`, `scan_mode`,
  `g_parse_type_was_enum`, `g_base_type_calls`; content copies of `struct_defs`, `field_defs`, `typedefs`.

### Method (B): instrumented throwaway build (never committed; `/home/dave/dcc-wt/s3p1-inst`, tools in `probe/S3p1/inst/`)
Around the replay the build memcmp's the whole .data+.bss image (`__data_start`..`_end`, 575 data symbols in `nm.txt`),
the used part of every heap container and the bytes of every live malloc block, masking only the stale tails of
tables that are written before read. A finding is logged as symbol or allocation site with the input file.
Corpora: tests + diag (all), probe/S3p1/cr, cr2, cr3 (incl. the 33 payload shapes and 799 mutants), probe/S3p3a/cr
(7 000+ files, 112 k findings before triage; `c.log`). Three runs: `a.log` before any fix, `b.log` after the first fix,
`c.log` after the last.

### Leaks found (what the run listed before the fix) and fixed
1. string pool (`nstrings`, `strings[]`, `string_wide`, `string_len`) - the reported one.
2. asm-name table (`nasm_names`) - the reported one.
3. `g_ident_counts`/`g_ident_count_n` (declared-name counters).
4. `g_decl`, `g_diag_error_count`, `g_funcptr_*`, `g_last_array_*`, `current_field_array_elem_size`,
   `g_tok_long_suffix`, `g_typedef_base_type`, `g_vla_*`, `g_ptr_array_dims` (now in `ParserState`).
5. scope arrays `block_*`, `g_scope_watermark`, `g_vla_scope_off` (scratch by construction, restored anyway).
6. `g_base_type_calls`, `g_parse_type_was_enum` (counters of the type parser).
7. mutation of an EXISTING global: `add_global` returns an existing entry of the same name; the replay's block static
   `__sl<f>_<seq>` collided with one (`probe/S3p1/cr/sg5/g5_364.c`, 1 file in 7 000) and rewrote `init_value`; the
   realloc of its init buffers could also leave a shallow snapshot dangling. No output effect was found (no shape I built
   made it visible: sg1.c/sg2.c in `probe/S3p1/rw3/` are identical to the parent on old and new head), so it is a defensive
   fix and has no failing-without-fix test; the instrumented run is its proof.
Tests (`RecordOnlyWalkRestoresTheTablesTests` in scripts/tests/test_s3p1.py): string-pool order and `_Z0002` name, expected
fragments from the PARENT dfc5696d; both PASS on the parent and on f66c3600 and FAIL on 190d5402.

### State table (every mutable global/static container; result of run `c.log`, 0 differences except the rows marked)
| class | symbols | status |
|---|---|---|
| RESTORED | everything listed under "restores" above | image/heap diff 0 after the fix |
| KEPT (intentional) | `g_s3p1_name_pos`, `s_cnt`, `s_ncnt`, `s_nrow`, `s_proof`, `s_enabled` (getenv cache), the `scan1_row` row table | the S3p1 record itself |
| SCRATCH, write-before-read | `block_rename_names`, `static_rename_names`, `forren_from_names`, `forren_to_names`, `for_scope_renames`, `for_scope_capacity`, `for_scope_entry`, `rename_name_slot` heap caches (keyed by depth/ordinal or for_seq; `for_scope_rename_reset` before use, counts restored so stale slots are dead) | grows only |
| SCRATCH, arenas | `narrow_*_scratch_arena/inited` (reset before use), `ast_switch_cases` (depth-indexed, written at switch entry), AST arena blocks (`HEAPMUT ast_build_stmt_at_depth`/64 KiB `xmalloc`: nodes of the discarded statement) | no live reader |
| STALE TAIL | `global_hash_next[>=nglobals]`, `globals/locals/struct_defs/field_defs/typedefs/strings/enum_const_*/asm_names/used_extrns/defs` beyond their counts | dead entries |
| UNREACHABLE | all other data symbols (e.g. peephole, MIR, output buffers, command-line options, lexer buffer position is restored by `lex_save/restore` of the caller) | 0 diffs in 7 000 files |
Anything the instrumented run shows as a difference outside the table would have aborted the finding review; none is left.

### Known leak that is NOT closed
After an error (rc 1) the partial `.mac` may still differ (scan 1 replays statements past the error point); stdout/stderr/rc
are identical. The rework 3 restore does not make it worse (cr3 invalid shapes: string order is now parent-identical).

## Rework 2 after the cr-s3p1 re-review (blocker: the replay renumbered local anonymous structs)
Cause: the replay re-parses the declarations of a rejected statement. An anonymous struct in it advanced
`g_anon_struct_counter` and S3p3a's `merge_local_anon_struct` folded the replay's parse into the entry scan 1's own
build had created, renaming that older entry in place (`-g`/`-gline` `;@dcc-struct ... "__anon_1"` became `__anon_2`;
E0541 text `struct __anon_10` became `__anon_11`). A counter restore alone does not undo the in-place rename.
Fix (all in `ast_scan_rejected_stmt`): besides the earlier counters it now saves and restores `nstruct_defs`,
`nfield_defs`, `ntypedefs`, `g_anon_struct_counter` AND content copies of the used prefixes of `struct_defs`,
`field_defs`, `typedefs` (undoes truncation and renames), and drops the globals the walk added
(`drop_globals_from`, dcc_symbols.c: block-static backing storage, block externs). The last item closed the non-blocking
item of the review: a program that fails before the generation pass no longer emits `dw 3`-style static data and
`_Z` blocks of a rejected statement (44 files x 5 modes of the cr2 mutants were mac-only diffs; now 0).
State audit of everything the replay's parse can touch: counters/frames/scopes/labels/enums (restored), struct/field/typedef
tables and anon counter (restored by content), globals (dropped), strings (probe rw3/inv1.c: string initialisers, externs,
block function declarations and statics in rejected statements of an invalid program give identical MAC/stderr/rc in
plain/-g/-gline/-fstack-check), `g_ident_counts`/address cache (not touched by a declaration scan;
byte-identity on 8 800 cr2/cr/S3p3a corpora x 5 modes x 3 envs confirms).
Records of an anonymous struct created during a replay: the tables are restored to exactly the pre-replay state, so the
generation pass recreates the same struct with the same id and number; the record stays valid for every program that
compiles. For a program that fails the compile no consumer runs. `scan1.replayed_rejected` counts replays.
Tests (`scripts/tests/test_s3p1.py`, expected values taken from the PARENT dfc5696d, run on both trees): `-g`/`-gline`
anon numbering (`__anon_1`), E0541 text/`__anon_10` and 8 errors, no `dw 3` after a failed compile (verified to fail
with the drop disabled). `ts3p1.cnt` golden is now byte-equal to the live counter file (includes the `--` line).
Proofs at 190d5402: gate-auto full PASS clean (history.txt), RG identical (5 modes) for tests+diag 1005, cr2 2799,
cr 961, S3p3a/cr 841 files x env unset / DCC_S3P1_VERIFY=1 / DCC_BIND_AUDIT=1 (36 runs, zero diffs), deadcode 103, MIR 7/7,
debugger 10/10, test_s3p1 10 OK, test_mir_integer_optimization 53 OK, ASan+UBSan over tests + cr/sg5 + cr2 shapes and mutants
+ rw3, verify on and off: no findings, perf diff = one appended `ts3p1` row.

## Rework after cr-s3p1 (blocker: scan 1 dropped declarations after a rejected statement), head 22dac470
Cause: scan 1's flat walk builds nested statements with the UNBOUND `ast_build_stmt`; `ast_stmt_supported` can reject
what the generation pass's bound build accepts (here `for (long a..; a++)` while `a` is still an enumerator, so the
`for` gate fails at "inc"). The `AST_COMPOUND` probe loop then `break`s and nothing of the statement's tail was
replayed, so later declarations of the block and of enclosing blocks were never recorded.
Fix: `ast_scan_for_stmt` now calls `ast_scan_rejected_stmt` for a rejected statement: a record-only replay
(`ast_scan_decls_only`) of exactly its declarations, in source order, with block/switch/for scopes, then every counter the
walk touches is restored (nlocals, local_size, scope_depth, forren, for/block/static/literal/licm sequences, nulabels,
label_id, has_call/has_vla, enumerators, scan_mode), so output stays byte-identical. A for-init with a storage class the
gate rejects is not replayed (the generation pass errors there; replaying it declared a static the parent never emitted,
caught by RG on `tests/diagnostics/ast-unsupported-for-declaration.c` and pinned by a unit test).

### Audit: every early exit of the scan-1 declaration walk
| path | skips later declarations? | now |
|---|---|---|
| `AST_COMPOUND` probe loop `break` on a rejected child (dcc_ast_stmt_classify.c) | yes (the blocker) | rejected statement replayed record-only after the gate |
| `FOR` gate: init storage class, function/no-object init, cond, inc, body rejected | yes: init and body declarations | init replayed (storage-supported only), body replayed |
| `IF` condition / branch rejected; `WHILE` / `DO` condition; `SWITCH` expression | yes: nested block declarations | replayed (if/else, loops, switch scope) |
| `LABEL` / `CASE` / `DEFAULT` wrapping a block | yes if the wrapped statement is rejected | replayed through the label/case body |
| `ast_build_stmt` returns NULL (statement the AST build declines; the lexer is left mid-statement and the flat walk misparses the rest, e.g. a stray `}`) | yes, and unrecoverable | function flagged **incomplete** (`s3p1_incomplete("build")`, counter `incomplete.build`); verify classifies uses as barrier `incomplete_scan1`; dcc rejects those programs in the generation pass too (zero on all valid corpora) |
| `static_assert` in a block | no (barrier span, no declaration) | recorded as `K_ASSERT` (`s3p1_assert`), counted barrier `static_assert` |
| block `typedef`, tag/enum in block | no | recorded (NS_ORD / NS_TAG), `tagblock` barrier for name-keyed bind |
| `#asm` / `asm` statements, VLA, dead (`if (0)`) spans | no: not declaration-bearing or replayed as ordinary spans | unchanged; dead spans/VLA covered by tests/ts3p1 and RG |
| `resolve()` with empty tables | n/a | `qsort` guarded for zero counts (UBSan finding) |
| same-block redeclaration `int x; int x;` | n/a (invalid) | `invalid_redecl` counter, no abort |
| enumerator hiding a variable that parent's live lookup still finds (parent miscompile, not fixed) | n/a | `enum_shadow` class, counted, no abort |
Consumers must treat a function with `incomplete.*` as having no record (documented in the `dcc_s3p1.c` header and
`src/dcc/README.md`); counter `incomplete.build` is 0 on every valid corpus (tests, sg5 400 programs, RG) and positive
only on invalid programs (mutants).

Rework proofs (head 22dac470): gate-auto full PASS; RG 1002 x 5 modes identical for env unset, `DCC_S3P1_VERIFY=1` and
`DCC_BIND_AUDIT=1`; fuzzsplit BLK1 161 ok / 39 limit-only, BLK2 171 / 29, FLT 118 + 2 INVALID, FRONT 34; deadcode 103;
MIR host 7/7; debugger host 10/10; perf diff vs parent: one appended `ts3p1` row, no `^-`; DCC_MIR_{CACHE,LIVENESS,
CFG_CACHE}_VERIFY sample of 41 files identical to parent; reviewer corpora (sg5 400 valid shadowing programs, mut1 400
invalid mutants, sh, m, m2, the blocker and parent-bug repros): zero output diffs vs parent, zero verify aborts, zero
`FAIL.*` counters; ASan+UBSan build (`probe/S3p1/asan/dcc`, `asanrun2.sh`) over tests/*.c, sg5 and the probes, verify off
and on: no findings. Cost: corpus aggregate (best of 3, load 13, noisy) plain parent 32.10 s vs 32.15 s (+0.2%), -g 9.63
vs 9.68 s (+0.5%).
New shapes in tests/ts3p1.c (`enum_for_shadow`, `enum_for_shadow_barriers`: enumerator + for-init shadow followed by
declarations in plain block, while, if/else, do, switch case, labelled block, nested for/blocks, `_Static_assert`, block
typedef) and test_s3p1.py (SHAPES for static_assert, redeclaration, enum shadowing global/local, enum-for under
while/switch/label/else; incomplete-build test; invalid for-init storage neutrality test).

## (original report for 59a533a0 follows)

## Deviations from the accepted plan (flagged)
- Producer is **scan 1 itself** (hash insert per declarator, interval append per block). No pre-pass, no rollback
  transaction, no whole-image digest, **no extra scan** (net scan count unchanged after S3p3b).
- Records exist only after scan 1; S3p6 ("flip scan 1") will need a pre-pass or its own producer.
- Not recorded: labels (function namespace) and struct/union members. Tags/enumerators declared inside expressions
  (`sizeof(struct{..})`, casts, compound literals) are seen only by the generation pass: counted as `gen.unscanned.*`.
- Invalid programs are only soft-checked (`invalid_function_unchecked` counter; the failure is dropped when errors != 0).
- `bind0` barriers: extern, funcptr, rowptr, array, tagblock (+ unscanned_enum) only; any other mismatch aborts under
  `DCC_S3P1_VERIFY`. Corpus: array 1, extern 1, funcptr 10, tagblock 93 (tlocanon/tfpraw/tlocansz dominate: local
  anonymous structs keep the name-keyed barrier of the bind arena).
- Table limits make the brief's adversarial file (3000 functions/globals, 1000 typedefs, 1000 structs) impossible:
  MAX_TYPEDEFS 512, MAX_STRUCTS 256, MAX_SYMS 4096, assembler symbol names ~2300. Scaling run uses N up to 1000.

## Cost (best of 5 user+sys, parent vs current; `probe/S3p1/cost2.sh`, `agg.sh`)
- Corpus aggregate, 807 tests/*.c compiled serially, best of 3 rounds: plain 31.79 s vs 31.96 s (+0.5%, within noise),
  -g 8.84 s vs 8.89 s (+0.6%).
- Adversarial (N functions + N globals + min(N/3,500) typedefs + min(N/3,250) structs): ms parent/current
  N=250 200/200, N=500 400/400, N=750 590/600, N=1000 820/810 (linear in both); RSS 16.4/16.0, 19.1/18.5, 20.5/20.8,
  22.8/22.9 MB. -g N=500 70/70.
- tbigfunc style (300 nested block pairs in main): 390/390 ms, 53.3/52.7 MB. Biggest corpus files a1, attnc11, cobint,
  forint: equal within 10 ms and RSS within 1.5 MB.

## Proofs at 59a533a0
- gate-auto full (focus ts3p1,tlocanon,tanonmax,tlocansz,tblkbind,tforinit) PASS (unit includes scripts/tests/test_s3p1.py).
- rgsplit RG 1002 files x 5 modes: env unset PASS, DCC_S3P1_VERIFY=1 PASS, DCC_BIND_AUDIT=1 PASS. (An earlier audit run
  at 6b41018b showed `tests/tstdc.c g mac` differing only by a `__TIME__` second rollover, same size, db line
  `09:17:43` vs next second; local reruns identical x3.)
- fuzzsplit BLK1 160 ok + 1 INVALID / 39 limit-only; BLK2 171 / 29 limit-only; FLT 118 ok + 2 INVALID; FRONT 34 ok;
  same tallies with `--env DCC_S3P1_VERIFY=1` (run at 6b41018b; the only later change is a verify-message buffer size).
- deadcode 103; MIR host tests 7/7; debugger host tests 10/10; `DCC_MIR_{CACHE,LIVENESS,CFG_CACHE}_VERIFY` sample of
  134 corpus files: rc equal to parent; perf diff: one appended row (`ts3p1`), no `^-` lines.
- Verify over all tests/*.c (807), diagnostics, mir-clobber and reviewer corpora (cr/{g,h,p,q,r,r2,s,s2}, 841 files):
  no abort, MAC identical to parent.
- New: tests/ts3p1.{c,h} (+ baseline and perf row), tests/baselines/ts3p1.cnt (golden counters),
  scripts/tests/test_s3p1.py (golden counters, clang/gcc oracle of the fixture output, barrier-class table, verify
  neutrality in plain/-g/-gline).
- Not done: statement expressions (GNU `({ })` is rejected by dcc: tgnuexpr), ASan/UBSan run of the final tree.
