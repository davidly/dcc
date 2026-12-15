# S2b report: build-time name prediction + DCC_BIND_AUDIT

Status: **BLOCKED** (two shapes the mirror cannot predict; no repair added). Branch `bind/s2b`, one commit `d54ff72e` on main `3f8af3b9`.

## What is predicted
`ast_bind_scope_*` (dcc_ast_build.c) mirrors `block_seq`, `for_seq`, `static_local_seq`, `scope_depth` and the per-scope rename ordinals while a statement tree is built, and stores on each `DeclSpan` the internal name of every block-local (`x#b<id>#<ord>`), for-init (`x#<for>#<idx>`) and static-local (`x#__sl<func>_<seq>`) declarator. The declarator list reuses `DeclSpan.bindings` (token-level, already function-free), so no lexer seek was needed. Accessor `ast_decl_span_predicted_name`.
Enable mechanism: `ast_build_bound_stmt` (begin + build + off), called only by `ast_process_statement` and the dead-code build in `dcc_stmt.c`. Off (spans `predicted=0`, audit skips them) in `try_narrow_*` probes (restore state), inline-body pre-builds (dcc_func.c, built before the function's locals exist), and `ast_scan_for_stmt` (scan pass). Seeded from live counters at each root (the build consumes none; `ast_process_statement` restores them before replay), so a wholly dead root never skews later roots. Switch pushes a scope (extra `block_seq` + depth), for takes `for_seq` without a scope, a compound pushes one.
`DCC_BIND_AUDIT=1` (new dcc_ast_bind_audit.c): `replay_declaration`'s real branch brackets each span; kind/source/internal name are compared with the live `enter_*_rename` result; mismatch or "predicted but never renamed" is `fatal`. Counter `S2b.audit_names` (DCC_BIND_STATS). Mutant check: breaking the ordinal increment is caught on the probe.

## Refactor / dead code
`format_block_decl_name`, `format_static_local_name`, `format_static_backing_name` (new, pure) and the existing for formatter replace the inline `sprintf`s in `enter_block_decl_rename`/`enter_static_local_rename`; `RENAME_NAME_SIZE` moved to dcc.h. Deadcode list: 103 entries, identical to main.
**For the orchestrator (S2a rebase):** `dcc_declarator.c` has a one-line change: the `sprintf(... "__sl%d_%d" ...)` of the static backing name is now `format_static_backing_name(...)`. S2a can use that formatter.

## Tests
`scripts/tests/test_bind_names.py` (2 tests: synthetic nested blocks/switch/for/statics/shadowing + tblkshd/tblkhide/tblkbind/tblkstor under DCC_BIND_AUDIT=1; asserts exit 0, no audit message, names compared > 0). No new corpus program/perf row.

## Results
- RG: raw `.MAC` + stderr identical to a parent build (main) for all 791 `tests/*.c` x {default, -g, -gline, -fno-narrow, -fstack-check} = 3955 compiles (version line `-dirty` ignored). Note: an early attempt to restore the counters in the dead-statement path made `tc99ctl -gline` differ (block ids appear in `_Z` debug scope names), so that attempt was reverted; the live naming is unchanged.
- Gate: `d54ff72e full PASS clean 2026-12-08T15:51:49+11:00` (history.txt). Fast gate on tblkshd,tblkhide,tblkbind,tblkstor,tc89decl also PASS.
- Fuzz (fuzzsplit, 3 hosts): BLK1 + FRONT without audit: PASS (BLK1 160+1 ok/39 limit-only, FRONT 34/34). With `--env DCC_BIND_AUDIT=1`, BLK1/BLK2/FLT/FRONT: BLK2 200 ok/limit-only, FLT 118 ok (2 INVALID, generator), FRONT 34 ok, **BLK1 seeds 58685 and 53968 fail the audit** (the two unpredictable shapes below).
- Audit over corpus: 791 `tests/*.c` + 189 diagnostics/dccpeep/mir-clobber/baselines fixtures: 4127 names compared, **2 mismatching programs** (tests/cobint.c, tests/tc99ctl.c). Audit-enabled CENSUS (3835 compiles, 3 configs; corpus + extended + BLK1/BLK2): 26365 names compared; mismatching programs: cobint, tc99ctl, extended 00199, BLK1 seed53968 (+ seed58685 in the fuzz run); 5 programs total, 2 shapes.
- Census (no env): vs a main build run through the same fuzzsplit CENSUS: 3657 common (cell,app) pairs, 6 differ by 2 counts in A-side keys (A1.ident_hidden, A5.ident_type_int; documented host-to-host variation, parent and current give the same counts locally); the rest is host sharding (extended programs compile differently per host). No S2b key appears without the env var.
- perf-rows changed: 0.

## Shapes the mirror cannot predict (the S2 finding)
1. **Replay-time inline statement-body expansion.** `ast_capture.c` ~615 replays a callee body (`static inline` with a statement body) via `ast_process_stmt_metadata`; every compound in it runs `enter_scope` and advances `block_seq` (also `for_seq`/static seq for loops/statics), but the callee body is not part of the caller's tree. Whether a call expands is decided at replay. Repro `~/dcc-plan/probe/S2b/repB.c`: `predicted 'b#b2#0', live 'b#b3#0'` (an inline call earlier in the same while body). Seen in cobint (live b15 vs predicted b6), BLK1 seeds 58685 (for-init `i14#4` vs `#6`) and 53968.
2. **Dead statement with a re-entry label (goto into a block).** In `process_compound`'s dead-code path the gate (`ast_stmt_supported`, whose block probes call `enter_scope`) runs before the replay without restoring `block_seq`/`for_seq` (unlike `ast_process_statement`), so live ids are skewed by the probe. Repro `repA.c`: `predicted 'b#b1#0', live 'b#b2#0'`; seen in tc99ctl and extended 00199. Restoring the counters there changes `-gline` output (RG break), so it is not done here. S3 must either keep this quirk or accept a deliberate id change.

Neither shape is a mirror bug; both come from replay-time counter consumption. Options for the S2 decision gate: (a) predict from the callee body when expansion is known at build time (unreliable), (b) have the mirror record only unskewed spans and rebind skewed ones at replay, (c) make live counters build-time-deterministic (output change to `_Z` ids).

## Bugs found, not fixed
None filed. Observations (no gap file): the dead-path gate skew (shape 2) and inline expansion advancing the block counters make `_Z####` debug scope ids depend on replay-time decisions.

## Files
src/dcc/{CMakeLists.txt, README.md, dcc.h, dcc_ast.h, dcc_ast_build.c, dcc_ast_metadata.c, dcc_ast_stmt_meta.c, dcc_declarator.c, dcc_stmt.c, dcc_symbols.c, dcc_ast_bind_audit.c (new)}, scripts/tests/test_bind_names.py (new).
