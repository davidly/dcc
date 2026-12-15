# S2a report: environment-driven local declarator resolve (review round 1, amended)

Branch `bind/s2a`, one commit `aa047ccb` (amended from `d8ca7b89`) "Make the local declarator resolve environment-driven (S2a)", based on main `3f8af3b9` (main has not moved).

## What changed
- `dcc.h`: `struct DeclEnv` (hooks: find_local, rename_local, rename_static, static_backing_name, const_fold, narrow_int_array, narrow_register_scalar, narrow_for_counter, declare_function) and `extern const struct DeclEnv DECL_ENV_LIVE`. `LocalDeclResult` gained `is_const_folded`, `const_value`, `pruned` (and lost `sym`).
- `dcc_declarator.c`: `decl_resolve_declarator` / `decl_resolve_static_declarator` take the env first; resolve only *decides* const-fold and prune (`pruned` evaluated at the token position the old late call saw); `decl_install_local` creates the zero-storage folded local; `decl_prune_unreferenced_local(r)` reads `r->pruned`.
- `dcc_decl.c`: `try_const_fold_local` -> `decide_const_fold_local` (decides only).
- `dcc_func.c`: `SpecParseState` extended with static_local_seq, for-decl nonobject flag, `current_field_array_elem_size`, `g_last_array_*`, funcptr declarator flags (array_len/is_array/is_funcret_decl), VLA pending + bound.
- `dcc_expr.c`: redundant prototype removed. README.md / SKILL.md one-liners.

## Review round (cr-s2a) changes
1. Parity: `spec_parse_restore` no longer restores the typedef/direct function-pointer prototype globals nor `g_ptr_array_*` (parent left them clobbered; restoring `g_ptr_array_*` changed -g metadata, probe r2.c). Removed with them (dead): `funcptr_prototype_snapshot_restore` (+declaration), the `ptr_array_*` and `funcptr` fields of `SpecParseState` and their save lines. A comment next to `SpecParseState` lists the fields INTENTIONALLY left clobbered (g_decl beyond the 3 volatile fields: s2ax1; prototype globals and g_ptr_array_*: s2ax3). Note: I also dropped the *direct* `g_funcptr_*` prototype restore (same snapshot function) on the same principle, since parity there is unproven.
2. Header comments (dcc.h `DeclEnv`, dcc_declarator.c) now state the real direct dependencies (g_decl, for_decl_seq, g_for_decl_saw_nonobject, scan_mode, error_here, check_local_object_complete, local_name_used_ahead, `decl_parse_static_declarator` without env).
3. `gaps/s2ax3.md` written (r2.c -g metadata defect, two .MAC lines, minimal repro).

## Evidence (on `aa047ccb`)
- Repros r1.c r2.c r3.c and my extra r4.c (nested arrays, pointer-to-array, funcptr array, static, VLA after a narrowable declarator; in probe/S2a/cr/): raw .MAC (minus version line) identical to build/dcc-parent in plain, -g, -gline, -fno-narrow, -fstack-check. r2 -g still shows `"n" ... 8 0 "4"` as in the parent.
- RG, local `rg.sh` (rgsplit.py NOT used, per orchestrator): 980 files x 5 modes, 0 DIFF (2m55s). (An rgsplit.py run I did earlier before the note flagged only tests/tstdc.c plain on mint, a `__TIME__` second-boundary flake; direct re-compare identical. That run is not used as evidence. Its remote scratch `~/dcc-sync-orch-rg-S2a` on mint and bee is removed.)
- deadcode.sh: 103 entries, identical to main; `test_legacy_emitter_removal.py` 7/7.
- Full gate: `aa047ccb full PASS clean` (local, 74s; focus tblkshd,tblkhide,tblkbind,tblkstor,tc89decl; focus is a comma list).
- Fuzz BLK1 + FRONT (local; mint/bee busy): BLK1 200 programs (limit-only 39, ok 161; frontend 17 ok), FRONT 34 ok: PASS.
- Census vs base 3f8af3b9, both local-only (`--hosts local`; a split run is not comparable: the remotes lack the extended-tests checkout and give different corpora): apps equal everywhere; per-key totals identical except A1.ident_hidden / A5.ident_type_int in nonarrow/stackcheck windows (+4/+1, +3, -6/+2), the known layout-dependent counters (gap s2ax2). Same failing files as base.
- perf rows changed: 0. No new tests (refactor).

## Process notes
- First-round `sed -i` slip (one mechanical call-site rename) remains; this round used only the edit tool.

## Bugs found, not fixed
- `gaps/s2ax1.md`: whole-`g_decl` restore changes tests/mm.c (second `register` declarator narrows). Decision for later batch.
- `gaps/s2ax2.md`: layout-dependent A1.ident_hidden / A5.ident_type_int counters (pre-existing).
- `gaps/s2ax3.md`: stale `g_ptr_array_*` leaks into -g metadata of a later scalar (parent bug, kept for parity).

## Open issues
None for S2a.
