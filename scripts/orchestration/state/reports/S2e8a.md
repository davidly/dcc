# S2e8a report

Branch `bind/s2e8`, head `79c62098` (one commit on 1bde0ade). Last `build/gate/history.txt` line:
`79c62098 full PASS clean 2026-12-09T23:31:41+11:00`

## What is bound now
Locals of a nested-block / for-init span that defines exactly one **enum** or one **named struct/union tag with a plain body** get `#d<id>` identity like any other span.
- Mechanism: the tags pass (`ast_decl_span_bind_tags`) records a generation-scoped proof (`AstBodyProof`, 8 entries: pos, gen, kind, name, sid, first, count, clean, type_names, g_decl snapshot, was_enum). The bind runs `parse_base_type` in a flag-gated read-only skip mode (`g_bind_tag_skip`, `dcc_types.c`) that scans the body, checks it against the proof and mutates no table, field, enumerator, tag id, `g_anon_struct_counter` or snapshot.
- Skip mode replicates the parent's `g_decl` reset made by member base-type parses (struct snapshot). Enums whose enumerators name a type (`sizeof(type)`, cast) cannot be replicated and fall back.
- Any doubt (no proof, overflow, anonymous, unclean, nested body / dimension tag, multi, generation mismatch, skip failed, tag-only) = old barrier + rollback of the partial bindings.
- `legacy_barrier` on the records: a virtual old barrier is kept for `ast_bind_declares_ident` (`bind_innermost(...,old_barriers=1)`) and the `hides_enum` value, so every consumer sees what the real barrier gave. BUG-208 is preserved (see below).
- Audit mode: `ast_bind_tables_digest()` (FNV over struct/field/enumerator tables, counts, anon counter) checked PRE/POST every span (fatal on mismatch).
- Counters: `S2e8.span_bound_{enum,struct}`, `S2e8.span_fallback.<cause>`, `S2e8.enum_hidden_pin`.

## Dead code removed
None orphaned; `deadcode.sh` count 103 (limit 103).

## Tests
`scripts/tests/test_bind_id.py`: new class `BarrierSpanIdentity` (8 cases: bound spans, fallbacks, hides, replays, no `#d` leak, parent match, reports match, audit independence). 76/76 OK (needs git-ignored `build/dcc-parent`). No fixtures or perf rows changed (perf-rows-changed=0).

## Verification
- Full gate PASS at 79c62098 (build, unit, diagnostics, known-bugs, diff-check, perf-rows, focus, runall stack/nostack).
- RG 997 files x 5 modes x peep/nopeep identical, `DCC_BIND_AUDIT` unset and `=1`.
- fuzzsplit BLK1 BLK2 FLT FRONT CENSUS PASS (env unset): BLK1 160 ok + 1 INVALID (known host-oracle seed, as in S2e7) / 39 limit; BLK2 171/29; FLT 118 ok / 2 INVALID; FRONT 34. With `DCC_BIND_AUDIT=1`: BLK1 161/39, BLK2 171/29, FLT 118/2, FRONT 34 = parent tallies.
- G4 (canonicalised pre-id MIR + `n->sym/type/hidden_sym/hides_enum/deferred_types` vs s2e8-base): 0 diffs on the 16 focus apps and on every hunt program (`probe/S2e8/g4cmp.py`).
- Hunt (`probe/S2e8/hunt8.py`, each program compared plain and audit vs the parent, with G4): directed 62, valid seed 11 x 3000, valid seed 31 x 2500, mutate seed 21 x 2000 (1009 invalid with diagnostics) = 7562 programs: 0 diffs, 0 G4 diffs, 0 `#d` leaks. ~2650 of each 3000 had bound tag spans (9469 struct, 4369 enum on seed 11).
- Table PRE/POST digest check ran under every audit compile above: no mismatch.
- CENSUS (tests corpus, `resid.py`): `M1.rewrite.flag_unbound` 184 -> 65 (brief baseline 176); `M1.alias_noted.flag_unbound` 43 -> 9; `S2c1.bind_skipped_span` 69 -> 5.

## Accepted-class diffs
None appeared (no INVALID same-scope redeclaration diffs).

## Residue (flag_unbound 65)
tfpraw 56 (anonymous tags: S2e8b), tptrcasg 4, torascop 2, tszderiv 2, tfuzzclo 1. Fallback causes on hunts: skip_failed (nested body, `_Static_assert`, enumerator naming a type), nested, anon, tag_only, no_proof (proof absent when the tags pass did not register, eg. failed replays), unclean (rare). multi/overflow/generation never fired.

## Bugs found, not fixed
- **BUG-208 (use number 208)**: wrong output. `for (enum{Q=1} B=Q; B<n;)` with a file-scope enum `B`: dcc prints `0 3` (ntvcm), host gcc `3 3`. Pre-existing in the parent, preserved by the `legacy_barrier` pin. Repro `~/dcc-plan/probe/S2e8/p06.c`; note `~/dcc-plan/gaps/s2e8x1.md`.
- Finding (same note): the parent's member base-type parses clobber `g_decl` flags (register/const/inline/noreturn/fastcall) after a struct body, and a const struct member assignment is accepted without error; skip mode reproduces this for structs because audit compares against it.

## Files touched
`src/dcc/dcc.h`, `dcc_ast_bind_audit.c`, `dcc_ast_build.c`, `dcc_types.c`, `src/dcc/README.md`, `.github/skills/dcc-project/SKILL.md`, `scripts/tests/test_bind_id.py`.

## Open
S2e8b (anonymous tags, ~56 in tfpraw) needs a generation-scoped mapping to the exact registration. Not started.
