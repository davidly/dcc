# S2e4 Phase 0 (head 0fcd036c, branch bind/s2e4, nothing committed, nothing stamped)

Verdict: NO SPLIT TRIGGER, no STOP-level finding. One measurement-only incident, see "Instrumentation".

## Instrumentation (uncommitted, in /home/dave/dcc-wt/s2e4)
Kept for stage 1: census bits `AST_BIND_CENSUS_ARRAY 16` / `_VLA 32` (dcc.h), predicates `bind_array_eligible` /
`bind_vla_eligible` (not yet in `bind_id_eligible`, which is UNCHANGED = slice || ptr), census sub-keys
(array: data/multi/float/struct/array_of/volatile/funcptr; vla: plain/rowstride), `MIR_ALIAS_FLAG_ELIGIBLE` rename,
`range_cut` counter generalised to pointer/array/vla.
TEMPORARY (removed before commit): `S2e4.p0.*` counters.
INCIDENT: my first temporary marker (`insn->divmod_cast_types = 77/78` on the Sym-name VLA_SIZE branches, to count them)
changed the output of ttrig/ptrig/tstr (RG: 12 DIFF, all hosts; the field is compared by later passes). Markers removed;
the rebuilt instrumented tree is RG PASS (997 files x 5 modes, all three hosts). The emitted-A5 counts below were taken
with the marker; the marker acts only after M1, so M1 numbers are unaffected. Lesson: no per-insn marker fields in the
final code.

## Census (instrumented, UNMODIFIED behaviour; deterministic `--fuzz 11460-11489 --extended-dir /nonexistent` 2499
compiles, and full default 3607 compiles; failures: 3 known tgnuexpr + fuzz-BLK1 seed53976 generator failure, full only)
| key | det | full |
|---|---|---|
| M1.alias_noted.array / .vla | 809 (53 apps) / 146 | 1604 (280 apps) / 1284 |
| M1.rewrite.array / .vla | 908 / 309 | 1067 / 2617 |
| M1.alias_rewrite | 993 | 3542 |
| array alias_noted sub-split | data 789, array_of 2, float 7, multi 7, struct 4 | data 1584, same rest |
| array rewrite sub-split | data 857, multi 14, struct 14, float 18, array_of 5 | data 1016, same rest |
| vla rewrite sub-split | plain 270, rowstride 39 | plain 2192, rowstride 425 |
| vla alias_noted sub-split | | plain 1079, rowstride 205 |
| sites array load / vlasize / objmerge | 189 / 718 (8 apps) / 1 | 335 / 728 (18 apps) / 4 |
| sites vla load / vlasize / objmerge | 218 / 86 / 5 | 1695 / 799 / 123 (54 apps) |

Excluded families inside array/vla kinds: volatile 0, funcptr 0, static 0 (the corpus counts volatile 627, static 142,
const 270, for_init 1841, unbound 180 belong to other kinds/flags and are unaffected). Row-stride VLAs (425 rewrites)
are `vla` kind sub-key `rowstride`; row POINTERS (4) and funcptr pointers (5) are pointer-kind, out of scope.
All array/vla aliases noted are predicate-eligible.

## objmerge retarget (SPLIT TRIGGER test)
Every merge touching an array/vla name: retarget = -1 (array 4, vla 123 on full; 1 and 5 on det); outer object >= 0 in
all. retarget >= 0: 0 (never; `internal_object_ge0` also 0 in every opcode). => no split trigger; objmerge keys must stay
unchanged by S2e4. The 56 merge apps are all fuzz BLK1/BLK2 seeds (none in tests/, none is a perf-row app: tforsco,
tmirfix are for_init/slice). S2e2 class-(b) seeds among them: 11467, 11473, 19016, 19019, 20219 (information only).

## A rows (consumers of `insn->name` between emission and `mir_resolve_decl_ids`)
Order in mir_end_function: prune_constant_unreachable, thread_jumps (neither reads names) -> mir_resolve_deferred_metadata
whose FIRST substantive actions are census deferrals, shadow begin, `mir_resolve_decl_ids`, `mir_rewrite_aliases`.
| row | consumer | verdict |
|---|---|---|
| A1 | sizeof-operand sites (S2e2 A1/A2): `mir_sizeof_operand_unreplayed`, `mir_ident_symbol`, deferred sizeof registration (4604) | read AST (`sval`, `sym`, `hidden_sym`), never `insn->name`; CLEAN |
| A2 | M3 deferred sizeof (13283+) compares `VLA_ALLOC` name to VLA_SIZE name, `mir_declared_*(insn->name)` | all after id pass (inside mir_resolve_deferred_metadata); stamped names already republished; CLEAN |
| A3 | `mir_declared_is_*`, `mir_repair_array_subscript`, `mir_infer_indirect_pointee_types`, `mir_repair_scoped_types`, `mir_try_resolve_deferred_member_address` | every caller inside mir_resolve_deferred_metadata after the id pass (re-grepped); CLEAN |
| A4 | `mir_propagate_fixed_local_pointers`, `mir_forward_named_byte_stores` | called from verify_and_dump/optimize, post-resolve; CLEAN |
| A5 | whole-VLA Sym branch `mir_copy_name(vla->name)` and index-root Sym branch `root->name` of VLA_SIZE | Sym names, not idents, not stamped, never M1-rewritten (0 hits); emitted: root 180 (46 apps), whole 86-90 (6-10 apps). Stay as-is: residue by design |
| A6 | `#vlasz`/`#vlasp` | local alloc Syms (`add_local_alloc`), never an ident insn name; CLEAN |
| A7 | M1 `range_cut` | 0 for pointer, array, vla (measured on the pre-stamp M1 stream, which is what stage 1 keeps) |
| A8 | initializer-built idents (replay) | decl_id 0 => residue (~10%, S2e2: 14/134); stay name-keyed |
| A9 | array narrowing (`try_narrow_local_int_array`, dcc_func.c 2734, speculative scratch parse + dcc_array_narrow.c) | reads `sval`/AST only; `decl_id` has no reader outside build/audit/mir_copy_ident_name (grep); scratch nodes discarded. CLEAN. BUG-197 stays byte-identical because no type/name-based decision changes |
| A10 | field/base collision (hit_both/hit_base) | 0 for array/vla; all hits name-only (load, objmerge, vlasize) |
| A11 | AST spelling readers (`mir_index_base_hidden` 3103/3221/4672, `mir_index_root`) | read AST spellings/opcodes; the A11 range heuristic only fires for aliases without `#b`: unchanged because M1 ranges are unchanged |
Opcode-gated pre-id name compares (`mir_set_initializer_target` 6877, `mir_set_vla_target` 6933, `mir_end_label_replay`
7036, compound-address 7260, `mir_capture_vla_restore`) key on Sym names of STORE/VLA_ALLOC/VLA_RESTORE/NOP, not on the
stamped LOAD/ADDRESS/VLA_SIZE: CLEAN.
Guard count: `visible_guard_aggregate` = 0 (no array/vla ident has a visible non-NULL n->sym; nested-block arrays are
hidden via `ast_block_decl_hides`, n->sym NULL). A for-init array hiding a visible symbol would hit the S2e3 guard and
stay unstamped (identity-only, safe).

## S2e3 13 rows on the new head
1-6, 9: re-verified (same sites; mir_publish_decl ~12514, resolve ~12671, M1 ~12463, mir_end_function ordering).
7: `mir_ident_name/mir_ident_symbol/ast_ident_symbol/sz_deferred_ident_type` read `sval/sym/hidden_sym`, never insn->name: OK.
8: `decl_id` readers (grep): dcc_ast_build.c:917 (stamp), dcc_ast.c:120 (zero), `mir_copy_ident_name` (1656), audit
module: OK, no others.
10-13 (`mir_bind_digest` effect on M1.alias_rewrite, shadow compare, deterministic counters, tests): not re-run at Phase 0;
they are acceptance checks at stage 1 (before/after census and shadow, expected `M1.rewrite.{array,vla}` decrease <=
`S2e4.id_insns_*`, objmerge keys unchanged).

## Expected after stage 1/2
vla load 1695 and array load 335 -> ~0 (residue: initializer idents); vlasize 799/728 -> ~10% residue; objmerge 123/4
unchanged. Residue is not a defect.

## Open points for the reviewer
1. The deterministic-census expectation "`id_insns` split by kind" needs `mir_publish_decl` to take a kind flag.
2. Row-stride VLAs share the `vla` kind (sub-key `rowstride`); brief covers them in stage 1; say if they should stay out.
3. Remaining S2e3 rows 10-13 are verified at stage 1, not now.
