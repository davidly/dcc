# S4a0 residue: what still depends on the M1 objmerge branch (input for S4a)

Stage 1 of S4a0 stamps every `MIR_OBJECT_MERGE` whose innermost open hider has a published declaration id
(`#d<id>`, resolved by `mir_resolve_decl_ids`). The M1 branch in `mir_rewrite_aliases` is KEPT because the merges
below are left on their spelling. All are stats-only counters (`DCC_BIND_STATS=1`); on corpus + BLK1 + BLK2 every one
of them is 0 and `M1.rewrite_site.*objmerge` is 0. They occur only in generated programs.

## Residue classes

| class | counter in the real run | minimal repro | bound by |
|---|---|---|---|
| R1 ineligible hider: row pointer `int (*d)[4]`, function pointer `int (*a)(int)` | `OM.hider_ineligible.pointer` + `M1.rewrite_site.pointer.objmerge.name` | `probe/S4a0/p/o3.c` f() | S2e12 / Track T (these declarators gain eligible records) |
| R2 hider in a span the bind gave up on: anonymous struct/union tag | `OM.id_unbound` + `M1.rewrite_site.struct.anon.objmerge.name` | `probe/S4a0/p/o3.c` g(); `probe/S4a0/names/n32_anon.c` (nested, inner anonymous struct under an eligible outer hider) | S2e8b (anonymous tags) |
| R3 same, multi-tag span (`struct P { struct Q { int a; } q; } b;`) | `OM.id_unbound` + `M1.rewrite_site.struct.objmerge.name` | `probe/S4a0/res/multitag.c` | S2e8b |
| R4 block hider whose name is longer than 61 characters: the alias `name#b<id>#<n>` is cut at 63 characters, loses `#b`, and M1 cuts its range at the first forward branch | `OM.long_name_skipped` (+ `OM.range_cut` and an M1 site) | `probe/S4a0/names/n62_cut.c` | needs a decision, see below |
| R5 typedef / `_Static_assert` spans that declare the spelling | `OM.id_unbound` | covered by the barrier test (`ast_decl_unbound_may_declare`), no object-hider repro exists: a typedef name cannot hide an object that a loop merges | S2e8b |
| R6 a NEWER same-spelling declaration still open at the loop header that the bind pass does not publish as visible: unused uninitialised `int d;` (pruned, no slot), `extern int d;`, `register int d;`, `int d, e;` shapes. M1 gives it a block alias, so it is the M1 hider (merge of a missing object = no code); the identity pass treats it as a hider WITHOUT identity (`ast_bound_hider` returns -1) | `OM.hider_ineligible` + an M1 objmerge site | `probe/S4a0/res/pruned_hider.c`, `probe/S4a0-cr/{pr1,ex1,fi1}/` | S2e-series visibility rule: give pruned/extern/register object declarators an identity (or an explicit "no object" marker) in the id table; until then they keep M1 |

Anonymous enum, single enum and one named struct/union tag are NOT residue (S2e8a records).

`int d; int d;` (both pruned) over an outer `int d = 1;` is covered by R6 (two invisible records: -1), so the reviewer's
audit-only false fatal (`probe/S4a0-cr/rd1/r00480.c`) is gone.

R4 is the only class that is not a binding gap: the identity of the hider is known, but M1 gives a truncated alias a
different (for-init style) range, so the stamp cannot reproduce it. Stage 2 must either (a) accept the output change
for names > 61 characters (a block alias should span its block; that is a latent bug of the M1 rule, but BUG-207
already rejects block names of 32+ characters at first use in several shapes, so the class is nearly unreachable) or
(b) keep the guard `strlen(name) > 61` in `mir_emit_object_merges` and delete the M1 branch only after (a) is decided
by the orchestrator. The probes show plain output equal to the parent for all 210 name-length programs even before the
guard; only the audit shadow (M1 vs identity) saw the difference, so (a) is expected to be byte neutral.

## Exact stage-2 steps (after R1-R3 are bound)

1. `mir_rewrite_aliases`: delete the objmerge branch (the `MIR_OBJECT_MERGE` arm of the alias rename and its
   first-forward-branch range cut for merges) and the `OM.range_cut` / `OM.range_cut_shadow` tripwires.
2. `mir_decl_id_shadow_begin` / the shadow flagging: stop flagging `MIR_OBJECT_MERGE` for M1 comparison (add a
   stats-only `OM.shadow_skipped`), as the shadow would now disagree by construction (audit fatal, experiment B).
3. Delete the `M1.rewrite_site.*objmerge` census keys, `om_kind_name` users that only fed them, and anything
   `deadcode.sh` lists as new (it must stay at 103 entries minus anything S4a legitimately removes).
4. `om_hider_id`: when no residue remains, turn `OM.id_unbound` and `OM.hider_ineligible` into fatals
   (`S4a.merge_unstamped`) so a new unbound shape cannot silently fall back to a spelling.
5. Keep `mir_alias_range_cut_kind`: it is still used by the census flags (~6958) and `M1.rewrite_note.range_cut`
   (~12811).
6. Gates: RG 997x5 (`.MAC`+`.DBG`), audit unset and `=1`, experiment B (branch off) on the 8 focus apps in 5 modes
   must be 0 diffs, fuzz BLK1 BLK2 FLT FRONT plus CENSUS with every residue counter 0.

## Wrong output on the parent

No residue shape gives wrong output on the parent. One unrelated parent bug found by the hunt is captured in
`gaps/S4a0x1.c` (a valid program rejected at `b[2]`, a for-init `int *b` hiding a function-level `struct S b`).
