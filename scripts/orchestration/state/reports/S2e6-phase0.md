# S2e6 report (worker w-s2e6) - PHASE 0 (nothing stamped)

Tree /home/dave/dcc-wt/s2e6 (bind/s2e6 from main d47e4aa1), parent snapshot /home/dave/dcc-wt/s2e6-base.
Counter-only instrumentation proven output-neutral: probe/S2e6/cmp.py --stats --audit, 50 focus files x 5 modes, 0 diffs vs parent.

## Census (deterministic `--fuzz 11460-11489 --extended-dir /nonexistent`, parent, unmodified)

M1.rewrite.struct 315 (29 apps) det / 520 full; pointer.struct 18/78; volatile.struct 0.
Sites det: address 152, memberaddr.base_name 136, load 13, store 5, unary 5, vlasize 4.

PREMISE CORRECTION (decides the retire count). The brief says "no flag_unbound row for struct". The census WITH the new
struct flag sub-keys (range_cut kind now includes struct) shows:

| bucket | det | full |
|---|---|---|
| rewrites total | 315 | 520 |
| bound + struct-eligible (retirable) | 190 | 395 |
| flag_unbound (struct declared in a tag-defining / typedef / static_assert span; `ast_decl_span_bind` sets bind_state 2, `ast_bind_barrier()`, S2c1.bind_skipped_span) | 125 (7 apps: tfpraw 56 union, tblkdtag 38, tgnarly 11, tfwdtag 7, torascop 7, tptrcasg 4 anon, tszderiv 2) | 125 |
| flag_for_init (tenumshd: address 4 + memberaddr 4) | 8 | 8 |
| bound-ineligible | 0 | 0 |

(The 8 for-init rewrites are inside the 190/395 eligible counts: stage 2.) The 125 unbound are the S2e8 barrier family:
NOT retirable here. Expected retire: det ~188 (cap 190), full ~375 (cap 395).
Per site, emission counters (marked idents reaching mir_copy_ident_name) vs eligible: det address 91=91, load 12=12,
store 4=4, unary 4=4, vlasize 1=1, memberaddr 76 vs 78 (2 residue); full address 166, load 29, store 20, unary 20,
vlasize 1, memberaddr 139 vs 159 (20 residue).
Memberaddr/vlasize residue = identifiers built inside declaration initializers (decl_id 0, replay-built; S2e10),
probes r2.c: `int y = a.m1;`, `int z[2] = {a.m0,a.m1};` rewrite with NO lookup, `struct S b = a;` marked;
`sizeof a` in an initializer likewise (vlasize unmarked). Sub-keys: union 82/127, anon 6/6, plain rest.

## Phase 0 table (line numbers re-grepped on this tree)

| # | verdict | evidence |
|---|---|---|
| 1 | clear | Pre-id readers take AST spelling/Sym/type, never `insn->name`: `mir_member_field` dcc_mir.c:2736 (`find_field_def(struct_id, node->sval)`, `ast_unique_field_by_name`), `mir_lvalue_type` :3260 (node), `mir_get_object(symbol,name)` (spelling), `mir_object_eligible(const Sym*)` :1050 -> 0 for struct. `mir_named_type` :9749, `mir_try_resolve_deferred_member_address` :11328 (callers :12272 in `mir_repair_scoped_types` called :13050/:13648, :13484, :13627) and its `find_field_def(...insn->name)` :11347 (field operand, never stamped) are all after the id pass (`mir_resolve_decl_ids` call :12947). |
| 2 | clear | `MIR_COPY_AGGREGATE` emit :5275, :7576, :7617 take node/addresses; `mir_lower_struct_value_address` :4294, `mir_lower_aggregate_call_address` :4082 read nodes; CALL_AGGREGATE `find_sym(node->a->sval)` :5265 spelling. `MX.struct_call_store` (:13388), `MX.struct_unary_elide` (:13770), `M2.struct_load_addr` (:13330) all run after :12947 on the resolved name. Probe: M2.struct_load_addr 13, struct_call_store 1, unary_elide 12 on det, unchanged. |
| 3 | clear | all `mir_try_resolve_deferred_member_address` / `mir_repair_member_array_subscripts` (:11268, :11355) callers are after :12947; bit-fields keyed by field. |
| 4 | clear | `mir_copy_ident_name` is the single copy site; sizeof sites emit `vlasize.name` (4 det rows: 1 stamped-eligible emitted, 3 initializer-built residue, +3 unbound in full); `mir_symname_size_noted` :1713 side table (S2e4) consumes at :12705. |
| 5 | clear | `mir_object_eligible` :1050 returns 0 via `type_is_struct_object`; no `M1.rewrite_site.struct.*objmerge` key in the det/full census (0). `-g`: struct non-object either way. |
| 6 | clear / needs-attention (unbound) | tag-defining span, typedef, anonymous: the declaration gets NO bound record (barrier) -> flag_unbound 125 (not stamped). Nested-block `struct T {..} t;` r4.c f5/f6/f7: unbound 4/4/6. Audit `type` check (`types_match` audit.c ~980) disagreements: 0 in det+full audit census (fatal otherwise). Same-tag struct/union clash untouched. |
| 7 | clear | `mir_current_inline_temp_id` :1864 matches `#itmp<digits>` only; `#clit/#itmp/#vla/#b/#__sl` prefix tests unaffected by `#d`; struct locals are not objects, so no `strstr(#b)` object logic is reached. S2c2.id_insns == id_m1_agree == 10394 det audit. |
| 8 | clear | field operands `mir_copy_name(insn->name,node->sval)` never stamped; CALL_AGGREGATE base_name from Sym name 0 census rows; sites by sub-key above (address 152/memberaddr 136/load 13/store 5/unary 5/vlasize 4; `M1.rewrite_site.struct.<sub>.<site>` now emitted). |
| 9 | needs-attention | initializer-built idents = memberaddr 2 det / 20 full residue + vlasize 3 (probe r2.c f1,f3,f4). Cap on retire; listed as residue (S2e10). |
| 10 | needs-attention | `S2e6.guard_visible.struct` is 0 pre-stamp BY CONSTRUCTION (counter sits behind `bind_id_eligible`); not measurable until stage 1. Hiding shapes (struct hides parameter / function-scope local / global): r4.c f1-f3, each 4 eligible rewrites, would be withheld by the guard if `bind_slice_eligible` is false for them. Expected residue; confirm count after stage 1. |
| 11 | clear | for-init struct: tenumshd `flag_for_init` 8; r4.c f4 `for (struct S s={1,2};...)` flag_for_init 2 + lookup_struct_for_init 1. Bound record exists; stage 2. A11 range cut for struct: `range_cut.struct` 0 pre-stamp, `range_cut_shadow` needs stamps (measure after stage 1). |
| 12 | needs-attention | `volatile struct S v`: census word counts kind volatile / sub struct (`M1.rewrite.volatile.struct` 4/2/4/7 in r3.c f1,f3,f4,f6; `volatile.struct` det census 0 rows); a struct with volatile MEMBERS but non-volatile object (r3.c f2) is kind struct. So `bind_volatile_struct_eligible` must be keyed on `is_volatile` of the object. ADDRESS `memory_flags |= 1` reads the live symbol (dcc_mir.c:3031, node->sym unchanged); late volatile pass `mir_declared_index(insn->name)` :14134 is post-id. Stage 3 rests on tests+hunt (zero population). |
| 13 | clear | diagnostics use AST spellings; stamps appear only in insn->name/base_name; `#d` oracle `grep -c '#d[0-9]'` over x.mac for probe files = 0 (pre-stamp trivially; the full oracle is part of the evidence set). NOP path handled by id pass + shadow since S2e5. |
| 14 | clear | shadow compare in `mir_decl_id_shadow_end` :12891; per-kind disagreement counters will be added with the struct kind (S2c2.id_insns == id_m1_agree today). |
| 15 | clear (no VALID diff found) | struct hiding a function-scope static of the same spelling not probed yet (needs stamps to compare); BUG-194 shape pinned: `tests/known-bugs/bug194.c` gives `dcc: fatal: MIR emission is required` rc=1 on parent AND instrumented tree. |

## Instrumentation state (to be removed after GO)
Temporary: `ast_bind_p0_*` (dcc.h, dcc_ast_bind_audit.c, hook in dcc_ast_build.c p_primary), `S2e6.p0.*` and `struct.eligible/unbound/for_init/bound_ineligible` site keys in dcc_mir.c.
Permanent: `AST_BIND_CENSUS_STRUCT`, `bind_struct_eligible` (not yet ORed into `bind_id_eligible`), sub-keys union/anon, `range_cut_kind` struct, guard counter.
