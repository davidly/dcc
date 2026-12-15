# S2c2a report (branch bind/s2c2a, commit 80147c32, base main cd0cbd25)

DONE. Part A only; Part B (S2c2b) untouched. No MIR change, no `decl_id` on AstNode.

## What changed
- Persistent per-function declaration id (`s_next_id`, reset in `ast_bind_function_begin`) plus an id->record table; `ast_bind_decl(id)`.
  Placeholder names `#bind<id>` use the id the record will get. `AstBoundDecl` gained decl_id, published, internal_name, offset,
  installed_type, declared_index.
- Bind is always on (env check removed). Tag snapshot (`rec->tags`) is taken only under `DCC_BIND_AUDIT`.
- `ast_bind_audit_declarator` -> `ast_bind_publish`: at the real install the record is published by id (S2c2.published); the S2c1
  field-by-field compare runs only under the audit. Structural mismatches / residue are now named
  "internal error: declaration binding: ..." fatals. Double publish with differing data is fatal (counter S2c2.double_publish).
- `ast_bind_function_end()` (before bind_stats_flush in finish_function_mir) counts S2c2.unpublished_at_function_end.
- Cursor renamed AstBindCursor / ast_bind_replay_enter/leave; replay inside scan_mode with a cursor is an internal error.
- coverage tsv: dcc_ast_bind_audit.c now `active-owner`. Docs/SKILL/README/CMake comment updated.
- Tests: scripts/tests/test_bind_id.py (ids==published, dead stmt unpublished, gate probe does not publish, output independent of audit, tblk* fixtures).

## Verification
- Gate: `80147c32 full PASS clean 2026-12-08T22:21:27+11:00` (an earlier FAIL line in history.txt at 22:20:16 was my wrong focus-apps syntax, not a code failure).
- RG vs main snapshot, env unset and DCC_BIND_AUDIT=1: 992 files x 5 modes identical (both). .DBG is derived from the .MAC, so identical.
- Fuzz (audit unset and set, identical): BLK1 200 (INVALID 1, limit-only 39, ok 160), BLK2 200 (limit-only 29, ok 171), FLT 120 (INVALID 2, ok 118), FRONT 34 ok; frontends 51 each ok. PASS.
- Deadcode: 103 = 103, diff empty. No perf_baselines row changed (gate perf-rows PASS).
- Census (deterministic corpus): all pre-existing keys equal main EXCEPT A2/A4/A5/A7 type-deferral counters, which grow because
  bind now builds spans; identical to main run with DCC_BIND_AUDIT=1 (verified: only audit_* vs S2c2.* keys differ). New keys:
  S2c1.bind_spans 4038, bind_skipped_span 55, S2c2.ids 4121, published 4107 (== main audit_decls 4107), unpublished_at_function_end 1
  (dead statement without label); double_publish never hit. Full-corpus table similar.
- Tag/block-shape sweep (2000 generated programs x 3 modes x audit on/off, new vs main): output identical; no internal errors.
  39 programs hit the pre-existing S2c1 audit false positive ("bind audit ... type bound != live") only under DCC_BIND_AUDIT=1,
  byte-identical on main (generator mixes `struct Ua`/`union Ua`, invalid C). Not caused by this batch.

## Compile-time overhead (A/B, same host, 5 reps, median wall)
| set | main | new | delta |
|---|---|---|---|
| corpus (8-parallel) | 4.461 s | 4.478 s | +0.38% (cpu +0.52%) |
| tblk* | 0.433 | 0.401 | noise |
| tcapblk -gline | 13.776 | 13.858 | +0.60% |
| mm.c | 0.033 | 0.034 | ~0 |
Pre-check not needed.

## Notes
- Process slip: one mechanical `sed -i` rename (ast_bind_audit_declarator -> ast_bind_publish) in dcc_decl.c/dcc_func.c; no content impact.
- `test_audit_is_off_by_default` in test_bind_audit.py is now trivially true; left as is.
- No bugs found in dcc. Known-bugs gate PASS.
