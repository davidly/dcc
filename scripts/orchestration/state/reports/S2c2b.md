# S2c2b report (branch bind/s2c2b, base main 3f3003b5)

## Phase 0: lowering-time consumers of a slice identifier's name (written before coding)

Slice ident = `AST_IDENT` whose overlay record is a bound, non-for-init, non-static, SC_LOCAL integer scalar (size 1..4,
no ptr/array/vla/volatile/const-folded/float/struct). Today such an ident lowers with `node->sym == NULL`
(`hidden_sym` set when an outer same-named symbol exists, `ast_block_decl_hides`), so `mir_ident_symbol()` is NULL, the
insn gets the source name (`resolve_local_rename(sval)`, equal to `sval` for these because the rename stack holds no
renames of a not-yet-replayed statement), `object == -1`, `inline_temp_id == 0`. Everything else is repaired by M1
(alias range rewrite, name+object), later M2 (retype by name) and `M1.object_rebind`.

Sites that read the name (or the symbol derived from it) of an ident at lowering time, with the effect of a `#d<id>` placeholder:

| site (dcc_mir.c) | what it does with the name | observable change with placeholder | how reproduced |
|---|---|---|---|
| `mir_ident_name` | returns renamed sval | now returns `#d<id>` | by design |
| `mir_ident_symbol` | `find_sym(name)`; hidden_sym check; `node->sym` if names agree | `find_sym("#d5")`=NULL, sym name differs = NULL. Legacy value is NULL too (outer symbol is `hidden_sym` and filtered) | identical (NULL) |
| ~2453 `mir_emit_ident_conversion` | copies name into MIR_UNARY flag 512 | name placeholder until id pass | id pass rewrites; M2 sees internal name afterwards |
| ~2937 `mir_lower_lvalue_address` | `symbol` NULL -> no register error; `insn->name`; `mir_get_object(NULL,name)` | none: `mir_object_eligible(NULL)` is 0 so object -1 for any name | id pass |
| ~3173 `mir_emit_ident_store` | name, `mir_current_inline_temp_id(name)`, `mir_get_object(NULL,name)` | inline temp id is only non-zero for `#itmpN` (a user ident cannot be named so): 0 both; object -1 both | id pass |
| ~3956 | only the register-address error message (needs non-NULL symbol) | none | n/a |
| ~4551 `sizeof ident` (VLA_SIZE flag 8/16) | raw `node->a->sval` copied | none before the id pass (name only read by deferred fix-ups, which run after M1) | converted to placeholder; id pass rewrites |
| ~4565 `sizeof` over index root | `mir_ident_name(base)` of an array base | excluded kind (arrays); base never has a decl_id | untouched |
| ~4586 `AST_IDENT` load | (a) `stdin/stdout/stderr` compare, (b) `find_enum_const(name)` when symbol NULL, (c) insn name, `inline_temp_id`, `mir_get_object(NULL,..)` | (a)(b): a placeholder would stop a local named like a file-scope enumerator / `stdin` lowering as CONST (latent pre-existing bug the brief says to keep byte-identical). (c) none | (a)(b) keep the legacy spelling (`mir_ident_legacy_name`); only the insn name becomes the placeholder |
| ~3152 member base_name, ~4688/~5264 member name | 3152: `node->a->sval` of a member base; 4688/5264: `node->sval`/`node->a->sval` of an AST_MEMBER = FIELD name, not a variable | a member base is a struct/pointer: never a slice ident | left source-name keyed (excluded kinds still repaired by M1) |
| ~6172 goto label | label name, not an ident | none | untouched |
| `mir_named_type`, `mir_find_object`, `mir_find_declared*` | callers are M2/M1.object_rebind/funcptr repair/entry-value init, all AFTER the id pass (or about declared symbols, not insn names) | none pre-resolve: no lowering code calls them with a slice ident's name | id pass runs before M1 |
| `mir_prune_constant_unreachable`, `mir_thread_jumps` (run before resolve) | name-agnostic | none | n/a |
| raw `node->sval` AST helpers (`mir_sizeof_operand_unreplayed`, `mir_inline_arg_is_body_independent`, 2869, 3002, 5180, 5742-5837) | AST-side symbol/enumerator lookups by spelling, never feed `insn->name` | none (sval untouched) | untouched |

Conclusion: no consumer needs a repair or a name-keyed fallback. The only place that keeps a name-keyed read is the
latent enumerator/`stdin` check (kept exactly as today by reading the legacy spelling, not a resolution fallback).
Open risks to be answered empirically: (1) a live insn whose id the replay never published, (2) M1 not rewriting some
insn the id pass would (range heuristics: `first >= count`, `scope_end < first`, unrenamed local with no alias),
(3) the object M1 would assign is computed at resolve time (`mir_find_replayed_object(internal)`), so the id pass must
compute it at resolve time too, only for decls M1 has an alias for.

All three were answered: no unpublished live id and no M1 disagreement in any test, sweep or fuzz run (see counters).

## Result: DONE (commit 1dacee45 on bind/s2c2b, base main 3f3003b5, one commit)

### What is bound
`AstNode.decl_id` is stamped in `p_primary` (only while the AST bind is building) on idents whose innermost visible
overlay record is a nested-compound-block, non-for-init, non-static integer scalar local (size 1..4; not ptr, array,
VLA, volatile, const-folded, float, struct). Lookup is innermost-first over ALL records (function declarators, pruned
records, barriers), so shadowing by an excluded declaration yields 0, never an outer id. A barrier is pushed whenever
a span is given up on (seek failure, typedef / static_assert / tag-defining span, `ok == 0`).
MIR (`mir_copy_ident_name`) names those operands `#d<id>` at four sites (assignment conversion, lvalue address, ident
store, ident load). `mir_publish_decl` (called by `bind_publish` at the real install) fills a per-function table
(reset in `mir_begin_function`). `mir_resolve_decl_ids` runs first in `mir_resolve_deferred_metadata`: each live insn
`name`/`base_name` of the form `#d<digits>` becomes the published internal name (when an alias was noted) or source
spelling, plus the M1-equivalent object; an unpublished id is a fatal internal error (no fallback). M1 still runs
(factored into `mir_rewrite_aliases`) for the excluded kinds, so it is unchanged on names already rewritten.
Under `DCC_BIND_AUDIT=1` a shadow copy runs legacy M1 and the result must agree (name, base_name, object).

### Left unbound (still M1-repaired)
sizeof operands, index roots, member bases, goto labels, for-init declarations, statics, arrays, VLA, volatile,
const-folded, pointers, floats, structs, and idents in inline bodies (built outside the bind arena, decl_id 0).

### Counters
`S2c2.id_insns` > 0 on tblk* (tests assert it, except tblkstor); `id_unpublished_live == 0` everywhere;
`double_publish == 0`; `id_m1_agree == id_insns` under audit. Census (CENSUS windows, 3 hosts): new key
`S2c2.id_insns 12285 / 567 apps`; every other key equal to the base census, except `A1.mir_ident_name_hidden`
(+15 on fuzz, +1 on tstatshd) which came from a duplicated `mir_ident_name` call at the converted sites. Fixed in
the final code (the helper now takes the already derived name); spot checks of seed69999 (42) and tstatshd (12)
equal base. Residual census noise: `A1.ident_hidden`/`A5.ident_type_int` differ by a few in 3 fuzz files in one
config between two census runs although re-running base and new back to back gives equal numbers (A-side rebuild
counters, not deterministic across runs).

### Verification
- RG (992 files x 5 modes): PASS env unset and PASS `DCC_BIND_AUDIT=1` (re-run on the final binary).
- Fuzz (before the counter-only edit): BLK1 200 (INVALID 1, limit-only 39, ok 160), BLK2 200 (limit-only 29, ok 171),
  FLT 120 (INVALID 2, ok 118), FRONT 34, each frontend 51: PASS, identical with `DCC_BIND_AUDIT=1`.
- 2000-program tag/block sweep: 39 failures, all the pre-existing S2c1 audit false positive
  ("bind audit ... type bound != live", audit only); no other failure.
- `scripts/tests` 532 OK (3 skipped); `test_bind_id` 9 tests (3 new: slice locals + M1 agreement, independence from the
  shadow check, excluded declarations carry no identity); MIR host ctest 7/7; ASan/UBSan 112 compiles clean.
- Compile-time overhead (CPU time, median of 5 interleaved, loaded host): corpus +0.15%, tblk* +0.18%,
  tblk* -gline +0.37%, mm.c +0.36% (limit 1%).
- Deadcode: 103 (limit 103).
- Gate: `1dacee45 full PASS clean 2026-12-09T00:22:21+11:00`; `PASS perf-rows`, no perf_baselines.csv row changed.

## Bugs found, not fixed: none

## Files touched
src/dcc/{dcc.h, dcc_ast.h, dcc_ast.c, dcc_ast_bind_audit.c, dcc_ast_build.c, dcc_mir.h, dcc_mir.c, README.md},
.github/skills/dcc-project/SKILL.md, scripts/tests/test_bind_id.py.
