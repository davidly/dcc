# S3p3b report (Phase 1 first, Phase 0 below)

## Phase 1 result (commit 9e9f2144 on bind/s3p3b, base 4794cd2c; S3p3a not yet merged)

Commit `Delete the second frame-sizing scan of each function body (S3p3b)`: `src/dcc/dcc_func.c` only (+18/-30). Second `scan_function_body()` call removed with its `asm_suppress_depth` bracket, `static_local_*` reset, `lex_restore`/`nenum_consts`/`opt_stack_check` restores and the `nulabels = saved_nulabels` restore (`saved_nulabels` deleted; the real build resets `nulabels = 0` anyway). Compensation: `saved_label_id = label_id` before scan 1, `label_id += label_id - saved_label_id` after its restore block. "Three passes" comments now say two. No new counters or stats. Deadcode list unchanged (103 = 103, identical files).

Gates on 9e9f2144 (all vs parent s3p3b-base = 4794cd2c):
- gate-auto full PASS clean (history.txt: `9e9f2144 full PASS clean 2026-12-10T06:40:16+11:00`): build, unit, diagnostics, known-bugs, diff-check, perf-rows (0 changed), focus tboolopt/tfuzzcl3/tgotocap, runall-stack/nostack.
- rgsplit full RG 998 files x 5 modes, env unset and `DCC_BIND_AUDIT=1`: identical result sets, 74 DIFF lines: 38 `-g mac` + 34 `-gline mac` (37 files, see below) + `tcapblk -gline err/rc`. plain, stk, nonarrow: zero differences; stdout/stderr/rc: zero except the tcapblk line, which is a harness race, not the change: tcapblk -gline writes a 644 MB MAC and the MIR selected stream fails with `cannot write MIR selected stream` when two dcc processes compile it concurrently (rg-run starts parent and current together; either one can lose, it was the parent in one of my runs, the new one in another). Run sequentially, parent and new MAC are byte-identical (version line excluded), rc 0 both.
- `-g`/`-gline` (`probe/S3p3b/gd2.py`, results gd2-g.txt gd2-gl.txt): all 38 + 33 diffs pass the resolver: every other line byte-identical, struct/field sets equal after resolving struct ids, exact-duplicate fields folded. 37 (-g) + 32 (-gline) are anonymous struct/union numbering (S3p3a class); `tests/torascop.c` (-g and -gline) is the nested-enum named-union class: 15 field records -> 9, duplicate records 10 -> 4, still >= 2 copies.
- COM bytes (`comcmp.py`, ./dccmake as chk.sh): tboolopt tfuzzcl3 tgotocap tgoto tvla + 40 others (every 17th tests/t*.c), peep and nopeep: 45/45 identical in both.
- fuzzsplit BLK1 BLK2 FLT FRONT: PASS. BLK1 161 ok / 39 limit-only, BLK2 171 ok / 29 limit-only, FLT 118 ok / 2 INVALID, FRONT 34 ok (frontend 51/51 each); equal to the parent tallies.
- ASan/UBSan (clang, scratch copy): 173 compiles (82 goto/switch/label tests + tboolopt + 60 diagnostics + 16+12 probes + torascop + tgoto, plain and -g): 0 findings.
- Compile time (user s, 3 runs each, base vs new): tbigfunc 1.29/1.28, tcapblk 1.65/1.64, fint/cint 0.10/0.08, tptrrhs 0.00: no measurable change (the benefit is removing a pass, not speed).
- Not run here: MIR host tests / debug-host ctest / DCC_MIR_CACHE_VERIFY (no code under their scope changed; the gate's unit stage passed). To re-run after the S3p3a rebase: rgsplit (both env settings), gate full, fuzz, COM sample, resolver on the then-remaining `-g` diffs (expected: torascop only).

Candidate bug (not logged in compiler-bugs.md, for the Track T batch that deletes `ast_unique_field_by_name`): `-g`/`-gline` debug metadata of a named local aggregate containing a nested enum/struct/union (tests/torascop.c `union item { long x; enum { extra = 3 } y; }`) lists its `;@dcc-field` records once per pass because `parse_tag_definition` re-parses the body on every pass instead of replaying the complete tag; plain output unaffected, and the duplicates keep `ast_unique_field_by_name` ambiguous, so they must not be deduplicated before that function is gone.

Process note (honest disclosure): the pass-count comment edits in `dcc_func.c` were applied with a one-off python replace script instead of the edit tool (same text as an edit would have produced; diff is reviewable). Scratch tools only otherwise (probe/S3p3b).

---

# S3p3b Phase 0 report (delete frame-sizing scan 2)

Base: 4794cd2c (S3p3a NOT merged; per-pass anonymous-struct duplicates still exist). WT /home/dave/dcc-wt/s3p3b, parent /home/dave/dcc-wt/s3p3b-base.
Nothing committed; tree reverted (`git status` clean, rebuilt). Scratch code saved as `probe/S3p3b/s3p3b-scratch.patch` (apply on 4794cd2c; env `DCC_S3P3B=1` trace, `DCC_S3P3B_SKIP=1` skip scan 2 + `label_id += scan-1 consumption`).
Tools in `probe/S3p3b/`: `trace.py` (state-image trace), `cmp.py` (base vs scratch compare), `gd.py` (-g diff classifier), probes `p01..p16.c`, diagnostics probes `e01..e12.c`, results `t-*.txt/json`, `rg-skip.txt`.

## Verdict

| gate | verdict |
|---|---|
| G1 `delta(scan 2) == delta(scan 1)` | **GO**. Every counter that scan 2 advances and that reaches output is `label_id`, and its delta equals scan 1's in 26/26 tests functions that consume labels and 2/2 in the diagnostics corpus. 0 unexplained divergences. |
| G2 MAC identical on probes + scratch full RG | **GO for plain, stk and nonarrow** (all 998 files x 3 modes identical, incl. tboolopt/tfuzzcl3/tgotocap). **`-g`/`-gline` differ in 72 runs (38 g + 34 gline, 37 files) = the known S3p3a class** (per-pass duplicate struct/field entries for function-local aggregates). One member of the class is a *named* local union, see "Surprise". |
| G3 diagnostics identical | **GO**. 194 files x 5 modes + 12 diagnostic probes: stdout, stderr, rc identical; only diff is the same `-g`/`-gline` class (`struct-member-no-progress.c`: local anonymous union). |

Decision needed: see end ("Surprise").

## 1. State delta trace (scan 1 / scan 2)

Method: scratch build snapshots the entire `.data+.bss` image (18.7 MB) at s0 (before scan 1), s1 (after scan 1), s1r (after the restore block), s2 (after scan 2), s2r (after its restore) and diffs them, mapping words to symbols via `nm`; plus recorded dimensions per function. Corpora: tests/*.c 804 files / 5837 functions (rc 803x0, 1x1) in modes plain, -g, -fstack-check, -fno-narrow (identical result in all four), and tests/diagnostics + tests/mir-clobber 194 files / 143 functions.

Counters, per function count with non-zero delta (tests):

| counter | scan 1 | scan 2 |
|---|---|---|
| `label_id` | 26 | 26 (delta identical in every one; 0 mismatches) |
| `g_diag_error_count` | 6 | 6 (same) |
| `g_anon_struct_counter` | 51 | 51 (S3p3a class) |
| `nstructs`/`nfields` | 68/68 | 52/53 (named local structs are found again, anonymous ones re-added; S3p3a class) |
| `nstrings` | 1175 | 0 (pool dedupes) |
| `nglobals` (local statics) | 120 | 0 (found again) |

Diagnostics corpus: `label_id` 2/2 equal, `nstrings` 2 and `nglobals` 10 only in scan 1. All other recorded dimensions show zero scan1/scan2 divergence in every function: local_size, nlocals, param_offset, posi, tokpos, line, tokline (= `_le`), has_call, has_vla, stack_check, static_local_seq/func_index, for_seq, for_decl_seq, compound_literal_seq, licm_seq, block_seq, scope_depth, vla fwd gotos, locals hash, errors, warnings, src_generation, nenum_consts, ntypedefs, ndefs, nused_extrns. (`scan 1 local_size == scan 2 local_size` in all 5837 functions.)

Exact list of state scan 2 advances (full image diff s1r -> s2r), and what happens to each when scan 2 is deleted:

| state | scan 2 effect | compensation |
|---|---|---|
| `label_id` | += scan-1 consumption | **required**: `label_id += (label_id after scan 1) - (before scan 1)` |
| `nulabels`, `ulabel_*` tables | stale/rewritten | none: restored to `saved_nulabels` by the first restore, reset to 0 by the real-build reset; stale rows only differ in ids, never read |
| `g_frame.local_size` (+ monotonic), `g_func_pass.*` (11 fields) | advanced | none: real build resets all of them explicitly |
| `g_vla_fwd_gotos`, `s_proof`, `locals[]` rows beyond nlocals | overwritten | none (rewritten before read; stale `locals` rows differ only in anonymous struct ids) |
| `ast_value_cache`/`ast_support_cache`, `g_base_type_calls`, stamps | memo/profile | none: stamp-gated, stamps monotonic, relative readers only |
| `g_diag_error_count` | += (scan-suppressed errors) | none: only used in before/after comparisons, absolute value never read |
| `funcptr_result_prototype` pointer of a local-static function pointer | fresh equal arena copy | none: identity only, contents equal |
| `g_anon_struct_counter`, `nstruct_defs`/`nfield_defs`, `struct_defs`/`field_defs` | anonymous (and, see Surprise, one named union) re-added per pass | **S3p3a class**: affects only `-g`/`-gline` struct numbering/`__anon_N` and field lines |
| `main_arena`, `mp_` (glibc) | malloc internals | noise |
| `nstrings`, `nglobals`, named structs, `ntypedefs`, `ndefs`, `nenum_consts` | NOT advanced | none |

No counter was found that cannot be compensated exactly.

## 2. What scan 2 reads that scan 1 changed

Scan 2 is not a pure replay of the original state, but everything it reads that scan 1 changed is either (a) already identical to what scan 1 saw or (b) not read for output:
- `nstrings`/string pool, `nglobals` (local statics), named local structs/typedef/enum: already present, scan 2 finds them (that is why they have delta 0), and scan 2 itself produces no output.
- Macros: expanded in place in `src` by `replace_source_range` (bumps `g_src_generation`, never rolled back); scan 2 and the real build both see expanded text. Removing scan 2 removes one re-lex of already-expanded text only.
- `current_local_bytes`/`max_function_local_bytes`/`_le` come from scan 1 only (taken before scan 2); `current_function_has_call/vla` are reset before the real build (dcc_func.c 3827-3828); `opt_stack_check` is restored by both restore blocks; `param_offset` is only changed by `add_param`.
- `lex_restore` is a plain struct copy (`g_lex = *s`), no include-stack interplay.
- Diagnostics: `dcc_error_at`/`warn_at` are suppressed under `asm_suppress_depth > 0` (both scans run suppressed), `lex_error_at` records nothing when suppressed, so scans print nothing and `errors`/`warnings` are untouched. `fatal()` would exit in scan 1 first.

## 3. Divergent functions

0 functions where scan 2 diverges from scan 1 in frame size, label count, local count, error count, warning count or `_le` (5837 + 143 functions). The only divergences listed by the trace are scan-1-adds/scan-2-adds-0 (strings, local statics, named structs) which are harmless to skipping, plus anonymous-struct duplicates (S3p3a class). The earlier `ulabel_hash` flags (9 functions in tgoto/tgotocap/tvla) were a metric artifact (stale label table of the previous function, since `nulabels` is not reset at function end); after hashing only the labels of the current function they vanish.

## 4. Label-bearing files

tboolopt, tfuzzcl3, tgotocap, plus tgoto and tvla: plain `.MAC` byte-identical to the parent with `label_id` compensation (RG plain/stk/nonarrow all pass for these files; `tests/tgotocap` etc. no DIFF line). COM is a deterministic assembly of the MAC (same m80c/l80c), so identical MACs give identical COMs; the explicit COM comparison is left to the gate in Phase 1.

## 5. Probes (probe/S3p3b/)

p01 labels/goto in nested loops, p02 switch in loops with case ranges, p03 compound literals, p04 local statics, p05 local typedef/enum/struct, p06 string literals, p07 static inline callees, p08 K&R/varargs, p09 narrowing/register/recursion, p10 `#pragma stack_check`, p11 `#define/#undef/#if` in a body, p12 VLA goto, p13 labels + for-init decls, p14 function at EOF, p15 anonymous-struct locals, p16 repeated labels across functions; e01..e12 diagnostics (error in body, nested-block warning, macro-expanded error, error after first statement, two errors, `#error`, `#warning`, undefined label, duplicate label, unterminated body at EOF, errors in several functions, error in static inline + local struct).
Result: 28 files x 5 modes: 140 runs; scratch without env is byte-identical to parent (0 differ, proves instrumentation output-neutral); with skip, 138/140 identical, the 2 differences are p15 `-g`/`-gline` (anonymous struct locals, S3p3a class).

## Scratch full RG (rgsplit, local+mint+bee, 998 files x 5 modes, `--env DCC_S3P3B_SKIP=1`)

74 DIFF lines: 38 `g mac`, 34 `gline mac`, plus `tcapblk gline err/rc`. The tcapblk gline err/rc lines are a transient host failure ("cannot write MIR selected stream" from the *parent* compile of a 644 MB output, /tmp pressure); re-run alone: parent and skip outputs identical (md5 equal after the version line). All 72 mac diffs are `-g`/`-gline` struct metadata (`gd.py`): either `__anon_N` struct/field numbering or `@dcc-var` type bits that embed an anonymous struct id. No plain, stk or nonarrow difference, no stdout/stderr/rc difference.

## Surprise (decision needed)

`tests/torascop.c` `-g`/`-gline` differs although it has no anonymous struct: a *named* local union `item` (nested block, shadowing the struct tag) with an inner enum definition has its field lines emitted 6 times on the base and 3 times with scan 2 skipped (`@dcc-field 3 "x"` x6 vs x3). So the per-pass duplicate-entry class is not only anonymous structs; S3p3a (position-keyed local aggregates) must make this union idempotent too, otherwise `-g` will move. Please confirm that S3p3a covers named local unions/structs that contain a nested enum, or add it to S3p3a/S3p3b; Phase 1 can start only on a base where all 37 files (list in `rg-skip.txt`) are byte-identical in `-g`/`-gline`.

## Timing

No measurable CPU gain on the slowest files (user s, base vs scratch skip): tbigfunc 1.30/1.31, fint 0.96/0.96, cint 0.96-1.16/1.08-1.15, tptrrhs 0.92/0.93, tcapblk 2.61/2.61. The benefit is simplification (one less speculative pass, removal of the `nulabels`/restore bookkeeping), not speed.

## Code-removal plan (Phase 1)

In `parse_function_or_global` (dcc_func.c ~3705-3730): delete the second `scan_function_body()` call with its `asm_suppress_depth++/--`, the second `static_local_func_index/static_local_seq` reset, the second `lex_restore`/`nenum_consts`/`opt_stack_check` restores, and the `nulabels = saved_nulabels` restore if nothing else needs it (the real-build reset sets `nulabels = 0`; keep `saved_nulabels` only if scan 1's restore still needs it). Add `label_id += label_id_after_scan1 - label_id_before_scan1` right after scan 1's restore block. Remove the explanatory comment of scan 2 and any helper orphaned (check with `deadcode.sh`, must stay <= 103).
