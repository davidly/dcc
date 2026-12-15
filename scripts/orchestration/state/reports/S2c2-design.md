# S2c2 design rationale (declaration-ID bridge + identity-keyed slice)

Base: bind/s2c1 @ eaa24e38. Brief: briefs/S2c2.md. Read-only study; nothing was built or run.

## Problem
MIR keys objects and instructions by SOURCE NAME (`mir_ident_name` = `resolve_local_rename(sval)`, `mir_get_object(sym,name)`).
Nested-block locals are unreplayed when their statement is lowered (`mir_capture_stmt` runs before `ast_process_stmt_metadata`),
so idents lower with `sym == NULL`, `object == -1`, and `mir_resolve_deferred_metadata` repairs them by name within an
instruction range (M1 alias rewrite, then M2 retype). rd-s2-names: MIR needs a stable declaration ID (identity at build,
name/offset late-bound at install) and records must not be raw pointers (AST arena resets per statement, `locals[]` slots reused).

## Design
- Persistent `decl_id` (function lifetime, monotonic, never reused) + id->record table in `dcc_ast_bind_audit.c`; S2c1's `all` list already has the lifetime.
- Bind becomes unconditional (a production consumer exists); `DCC_BIND_AUDIT` keeps only the semantic compare.
- Install publishes (internal name, offset, type, object) under the id at the REAL replay only, via the S2c1 audit cursor (span + declarator index; `!scan_mode`). Probes/scan passes assert-never-publish.
- Ident nodes get `AstNode.decl_id` from the overlay (innermost first) AFTER the enum checks. `n->sym/type/hidden_sym/deferred_types` untouched (that is S3), which is what makes output identical by construction.
- MIR: `mir_ident_name` returns `#d<id>` for such idents; an id pass before M1 rewrites name/object from the published entry; M1 then skips them. Shadow-check against legacy M1 under the audit env var (scaffold, removed in S4a).

## Slice chosen
Non-static scalar integer locals of nested compound blocks, referenced by plain identifier in the statement tree.
Why: they are exactly `mir_object_eligible` and exactly what M1/M2 repair, so effect is observable; no statics (backing names),
VLAs (`#vlasz`), for-init (M1's loop-exit heuristic range), aggregates, or initializer idents (built at replay with live symbols).

## Alternatives considered
- Counter/name prediction at build (S2b): dead; inline-body expansion and gate probes consume caller counters.
- Raw `Sym *` / record pointers in AST or MIR: dangling after arena reset and `locals[]` reuse.
- Name-keyed late rebinding (extend M1 range logic): keeps the heuristics S4 must delete; no identity.
- Audit-only/env-gated consumer: proves nothing for production; bind must be always-on.
- Binding `n->sym/type` now: changes `deferred_types`/`hidden_sym` behaviour, output diffs; belongs to S3.
- For-init or statics as first slice: more ranges/backing names; weaker evidence per unit risk.

## Risks (ranked)
1. Lowering-time lookups by source name that today accidentally find an OUTER same-named declaration (`mir_named_type`, declared tables, `mir_current_inline_temp_id`): a placeholder misses them. Mitigated by M2/id pass recomputation; unresolved shapes are STOP.
2. Live insn whose id is never published (statement lowered, decl never replayed, MIR kept). Unknown until corpus run; brief says BLOCKED, no name fallback.
3. Always-on bind cost: it re-runs narrowing look-aheads and saves/restores large parser state. Budget ~3% with a cheap pre-check fallback.
4. Residue-check `fatal`s become production fatals (turned into named internal errors; corpus must have none).
5. Ident struct copies/clones (`dcc_ast_stmt_meta.c` ~145, `dcc_ast_support.c` ~2806/2990, capture ~452) carrying stale ids; inline-synthesised idents must be 0.
6. Raw `node->sval` name copies in `dcc_mir.c` (~3152, ~4551, ~4688, ~5264) bypass `mir_ident_name`: must be converted or the slice is half-keyed.
7. Latent bug: file-scope enumerator shadowed by a block local lowers as CONST via `find_enum_const`; placeholder naming could change it. STOP, don't fix.

## Split estimate (honest)
One batch is borderline: always-on bind (A) and the MIR consumer (B) each carry a distinct high risk and a distinct gate story.
Recommended split, already structured in the brief:
- **S2c2a**: persistent id + table, unconditional bind with cost measured and residue fatals renamed, publish-by-id at real install with asserts and counters. No MIR change; RG identical is near-trivial; value = proven cost, proven publish-once/no-probe invariants.
- **S2c2b**: `AstNode.decl_id`, overlay lookup in `ast_build_primary`, `mir_ident_name` placeholder, id-keyed pass before M1, shadow-check. This is where BLOCKED is most likely (risks 1, 2, 6).
Worker does A, gates it, then B; if B blocks, deliver A as `(S2c2a)` HANDOFF with repros. Effort guess: A about 1 day-equivalent; B 2-3x A, dominated by byte-identity triage.

## Open questions for the orchestrator
- Is a ~3% compile-time budget acceptable for always-on bind? (Perf rows are output metrics; compile time is not gated today.)
- Should S2c2b be a separate worker/worktree once A merges? The brief allows either.
