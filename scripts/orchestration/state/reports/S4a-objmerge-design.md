# S4a objmerge design (read-only investigation, base 1bde0ade)

**Verdict: GO-identity-neutral.** A merge can be retargeted by declaration identity
(`#d<id>` of the open hiding declaration, resolved by the existing id pass) with
**0 byte diffs** over every population tested and **0 residual `M1...objmerge` hits**.
The objmerge branch of M1 can then be deleted. No output change, so no perf/COM
movement and no user decision is needed. The "keep a reduced M1 for merges"
fallback is not needed.

## 1. Census (default config = tests + BLK1 + BLK2, 1203 compiles; trace counts == census)

347 objmerge sites in 170 apps (the plan's "~343" is this per-config number; x3 configs ~1041).

| Split | Counts |
|---|---|
| group | tests 13, BLK1 162, BLK2 172 |
| hider kind | vla 123, pointer 108, slice 96, for_init 12, array 4, volatile 3, float 1 |
| deterministic census (`--fuzz 11460-11489`, 2499 compiles) | tests: float 1 + for_init 12 (tfshome, tenumsh2, tenumshd, tforsco, tmirfix); seeds: pointer 7, slice 7, vla 5, array 1 = 20 sites; `M2.merge_to_load` 10 in 8 seeds |
| tests per app | tforsco 7, tenumshd 2, tenumsh2 2, tmirfix 1, tfshome 1 |

### Class table (Q1)

In **every** one of the 347 trace lines the merge's object is the OUTER same-spelled
object (`same=0`, `old_obj>=0`); no merge ever carries the inner alias's own object.
M1 matches `strcmp(insn->name, alias_source)` inside the alias range, innermost alias wins.

| Class | M1 does | Sites | By kind | Where |
|---|---|---|---|---|
| A: inner alias has an object at emission | retargets outer merge to the INNER object -> **duplicate inner merge** (82 of 85 have the inner's own merge in the same run); perf-load-bearing | 85 | slice 72, for_init 12, float 1 | all 13 test sites + fuzz |
| B: inner alias has no object (`inner_obj=-1`) | retargets to -1; `M2.merge_to_load` turns it into a LOAD of the inner name | 262 | vla 123, pointer 108, slice 24, array 4, volatile 3 | fuzz only |

`M2.merge_to_load` census counter 170 counts function-phase changes (82+88), not sites.
So this is an M1 artefact: the merge "follows" the alias of the same spelling. It is
exactly what the architecturally correct rule describes; M1 just derives it from names.

## 2. Experiment results (Q3) — scratch worktree, `.MAC` compared from line 2 (line 1 = version string)

| Config | tforsco/tmirfix/tfshome/tenumsh2/tenumshd x default,nonarrow,stackcheck (15) | det seeds 11460-11489 x 3 modes (90) | 80 top-objmerge apps x default,nonarrow (160) |
|---|---|---|---|
| A `DCC_OM_ID=1` (identity stamp, M1 merge branch still on) | 0 diffs; OM.id_rewrite 39 = M1 sites | 0 diffs; id_rewrite 60; merge_to_load 30 preserved | 0 diffs; id_rewrite 502; merge_to_load 194 |
| B A + `DCC_OM_SKIP=1` (M1 objmerge branch disabled) | 0 diffs | 0 diffs | 0 diffs (id_rewrite 502, merge_to_load 194) |
| C `DCC_OM_SKIP=1` only (control, = suppress merge rewrite) | tforsco, tmirfix differ in all 3 modes (reproduces S2e2; tforsco COM 6144->6400) | not run | 16 diffs: tforsco, tmirfix, seeds 11467, 11473, 19016, 19019, 20205, 20219 x 2 modes |

Under B no `M1.rewrite_site.*objmerge` key remains. `DCC_BIND_STATS=1` output is identical.
Identical MAC implies identical cycles and 128-byte COM size; perf not separately measured.
The control shows the duplicate inner merge (class A) is load-bearing, and the identity
rule preserves it (it still retargets to the inner object), so no compensating MIR-pass
change is required. (If a later batch wants to drop the duplicate, that is a separate,
output-changing "loop-carried object" optimisation with its own perf gate; not needed here.)

## 3. The rule (Q2)

**Rule:** at merge emission, for each existing object O at a loop header, find the
innermost OPEN bound object declaration H that hides O's spelling. If one exists stamp the
merge name `#d<H.decl_id>`. The existing id pass (`mir_resolve_decl_ids`) then resolves it:
H aliased -> `insn->name = H.internal`, `insn->object = mir_find_replayed_object(internal)`
(class A: inner object, or -1 -> M2 LOAD, class B); H not aliased -> name reverts to the
source spelling and the merge stays on the outer object (identical to M1). No M1 involvement.

"Open" = `declaration_scope_ends[d] < 0 && declaration_scope_labels[d] < 0`, which
reproduces M1's alias range in all tested cases (block alias range = [placeholder,
scope_end); a for-init gets `declaration_scope_labels = end_label` after the for is lowered
so its range is the whole for). The first-forward-branch range cut applies only for
`scope_label<0` and non-`#b`/`#__sl` names; census `range_cut` = 0 everywhere (tripwire counter).

**Ordering constraint (why data must come from the bind):** `mir_capture_stmt` lowers the
whole compound (with its nested loops) BEFORE `ast_process_stmt_metadata` replays the
declarations, so at emission the hider is not installed, not in the symbol table, and its
alias is not noted. Only (a) AST-build-time `AstBoundDecl` records (function lifetime,
`DeclSpan.bound` list) and (b) the lowering's own `mir.declaration_*` tables exist. The id
pass runs after replay, which is what makes the `#d<id>` placeholder resolvable.

**Data needed at the emission point** (scratch patch, +74 lines, 3 files):
1. `const struct AstBoundDecl *ast_decl_bound_records(const struct AstNode *)` accessor
   (returns `sp->bound` when `bind_state==1`), `dcc_ast_build.c` + `dcc.h`.
2. A per-declaration table of record heads, filled in the AST_DECL lowering case
   (`om_note_decl_bound(mir.declaration_count, node)`, before `++mir.declaration_count`).
   Purer: store the head in `mir.declaration_*` proper.
3. `om_hider_id(name)`: innermost open declaration whose bound list has an `is_object`,
   non-`barrier`, `decl_id>0` record with `source_name == name`; called from
   `mir_emit_object_merges` (WHILE/DOWHILE headers ~6106, non-constant-trip FOR ~6175).

**Remaining name comparison / purer form.** The scratch rule compares O's spelling to the
hider record's `source_name` over open scopes: a scope-hiding query on bind data, not an
ident-to-declaration guess, but still a spelling test. The architecturally pure form is
"a merge follows the alias of its object by published object index": record at bind time,
when the overlay (`ast_bind_lookup_ident`) already finds the shadowed declaration, a
`hides` link on H's record, and give each object its declaring decl id at creation
(`mir.objects[i].decl_id`; function-level outer locals are mostly not id-eligible today, so
this needs an id for outer declarations too, or a barrier-safe fallback). Then the merge for
object O is stamped with the id of the open H whose `hides` chain reaches O's declaration.
That variant has not been built; the spelling form above is proven neutral and is the safe
first step. Recommend shipping the spelling form (batch 1) and the `hides`-link form only if
the S4a invariant wants zero spelling comparisons (batch 2, same Phase 0 table).

**Invariant:** every MIR_OBJECT_MERGE emitted inside an open hiding declaration's range
carries a `#d<id>`; after `mir_resolve_decl_ids` its name/object equal what M1 produced.
`OM.id_rewrite` == former M1 objmerge site count; residual M1 objmerge hits == 0.

## 4. Batch design (S4a-0: "objmerge by decl id")

| Item | Detail |
|---|---|
| Predicate | innermost open bound `is_object`, non-barrier, `decl_id>0` record spelled == merge name, at merge emission |
| Hooks | accessor `ast_decl_bound_records`; AST_DECL lowering (record heads); `mir_emit_object_merges`; id pass (unchanged); audit shadow `mir_decl_id_shadow_begin` must treat OBJECT_MERGE like other id-stamped insns; then delete the `strcmp` objmerge branch in `mir_rewrite_aliases` |
| Counters | `OM.id_rewrite` (== 347/config), `M1.rewrite_site.objmerge.name` -> 0, `OM.id_unbound` (hider found by name but no record; tripwire 0), `range_cut` tripwire 0, `M2.merge_to_load` unchanged (170) |
| Phase 0 table to fill | per kind (vla 123, pointer 108, slice 96, for_init 12, array 4, volatile 3, float 1) and class (A 85, B 262): stamped vs M1-hit, per config (default, nonarrow, stackcheck) |
| Gates | byte-identical `.MAC` vs base on tests + det seeds + BLK1/BLK2 x 3 configs; tforsco, tmirfix, tfshome, tenumsh2, tenumshd explicitly; perf_baselines untouched |
| Risks | see section 5 |

## 5. Risks

- Records are function-lifetime; the scratch table stores record heads (not nodes), so no dangling AST pointers, but the table must be reset per function.
- A hider whose span has no bound record (bind_state 2 / barrier span, funcptr and similar) cannot be stamped and would still need M1. None occurred in the 347 sites or the 80-file sample; the `OM.id_unbound` tripwire guards it. If the barrier/scalar-51 residue (separate S3 item) is removed first, this vanishes.
- Unpublished-id fatal in `mir_resolve_decl_id_field` if a stamped hider's replay never publishes: not seen; for unaliased hiders the name falls back to the source spelling.
- Multiple declarators per span: the lookup walks the whole `next` list.
- Object filters that run after the id pass (`mir_find_replayed_object`, `mir_filter_*`) see the same object as before (A/B show 0 diffs).
- Only run on objects present at emission: statics are not `mir.objects`, so no static-alias merge exists.

## 6. Interactions

- **51-62 char static alias truncation (`bind_static_name_fits`):** no direct interaction; merges are emitted only for `mir.objects` (statics are not objects) and only the `#d<id>` placeholder (short) is stored in the insn name. Resolved internal names are 64-byte `MirDeclId` buffers, same as other id-stamped insns; nothing new truncates.
- **BUG-194 field-name collisions:** unrelated site class (memberaddr/loadind/storeind carry field names); merges carry object names only. The ~10 field-collision sites (~3 apps) remain a separate S4a prerequisite.
- Other S4a prerequisites unchanged: barrier spans / scalar 51 / flag_unbound, for_init 26 replay-built initializer idents.

## 7. Recommended order

1. S4a-0 objmerge identity (this memo, spelling form, neutral). Removes ~347 of ~470 residue sites.
2. Field-collision (BUG-194) identity, barrier/scalar-51, for_init-26 as per S3.
3. S4a: delete `mir_rewrite_aliases` once all residue counters are 0.
4. Optional later: `hides`-link purification (zero spelling) and, separately, an output-changing "loop-carried object" rule only if it can be shown perf-neutral.

## 8. Disclosures

Scratch only, never committed; worktree removed. Hygiene slips in scratch: one `sed -i` and one python one-liner on scratch list files under the worktree's `build/` (harmless); python heredocs only for reading/analysis. No hosts, gates, or perf tools used; no writes to /tmp.
