# S3p7e Phase 0 report: a bounded, zero-regression path to the S3p7a flip? (design probe, Opus)

Base `9642a17a` (main, P1g landed). Nothing committed, staged or pushed. Worktrees (detached, uncommitted):
`/home/dave/dcc-wt/s3p7e-base` (parent), `s3p7e-flip` (flip, given), `s3p7e-proto` (flip + kernel-view prototype + env-gated
scratch dumps; = `probe/S3p7e/proto-flipview.patch` + generated `src/dcc/dcc_mir_machine_kview*.inc`), `s3p7e-pview`
(parent + the same adapter and table, flip OFF; = `view-only.patch` + generated inc). Probe artefacts in
`~/dcc-plan/probe/S3p7e/`: `kd.sh` (per-function matcher-entry MIR dumps), `k7an.py` (diff classes), `kvgen.py` (view
generator), `k7ctx.py`/`k7fn.py`/`fsz.py`/`funclen.py`/`cens.py` (readers), `gab.sh`/`gab2.sh` (G ablation), `tw1.c` (twins),
dumps `kp/ kf/ vp-*/ vf-*/ gp*/ gf*/`, logs `gate-flipview*.log`, `rg-*.log`, `census-*.log`, `census-cmp.txt`, `handoff.md`.

## Verdict: GO-WITH-CHANGES

K is solved: one generic mechanism (digest-gated "kernel views", S3) makes **all 27 kernels / 28 functions plus the two
spilled-selector semantic kernels behind the tpeepi/tpihexb "internal growth"** byte-identical to the parent on the flip
tree. Measured gate: **133 -> 43 regressing rows (45 -> 20 apps), all 90 K rows gone, 0 new rows**; the 43 left are
exactly S3p7c's G rows (36 with the parked P2). The adapter is dormant on the parent by construction (RG below).
G needs the user's decision: every G row reduces to one root cause (the typed path's explicit conversions and typed
increments, which the deferred dialect leaves implicit); the parent's own function-scope twins pay the same cost, so a
parent perf win exists in principle, but it is parent-visible and the one measured generalisation (S3p7d "P2b") newly
regressed 3 parent apps. The user must pick: (B) re-record the <= 36 small G rows (+0.0..+7.5 %, all `t*` feature tests)
when the flip lands, (C1) one more Phase-0 measure of an "implicit-conversion canonical form" with the stop rule below,
or (Gv) extend the views to the 20 G functions (zero rows by construction, but it special-cases generic code of test
apps: not recommended).

| Gate | Result |
|---|---|
| G1 chosen K mechanism + soundness + rejected alternatives | MET (Q1): S3 digest-gated recorded view; S1/S2/S4 rejected with measured reasons |
| G2 >= 5 prototype kernels byte-identical, parent unchanged | MET, exceeded: all 30 functions (every class) byte-identical in plain, perf config (`-fstack-check -ffloatio -flongio`) and `-c`; gate 133 -> 43; parent+view RG over 13 750 files x 6 modes: see Q2 |
| G3 every G/K-internal family: root cause + fix-or-cannot | MET (Q3): K-internal = lost spilled semantic kernels (fixed); G = explicit conversions / typed increments (ablation + twins), fix = parent-visible canonical form, risk measured by S3p7d |
| G4 payoff table | MET (Q4): census base vs flip, named machinery ~2.4 kLOC, what still blocks |
| G5 plan + verdict | MET (Q5) |

## Q1. K-group mechanism (G1)

**New measurement that changes the picture.** S3p7b compared MIR at the `DCC_MIR_REPORT` point. The kernels run later,
in `mir_try_emit_scheduled_machine_cfg` (`dcc_mir_machine_emit.c:684`, the single entry of all 27 kernels, called from
`mir_try_generated_candidate`, `dcc_mir_select.c:4296`). Dumping every field of every insn there (`kd.sh`, env
`DCC_S7E_DUMP`; parent = proto with `DCC_S7B=5`, verified `.mac`-identical to `s3p7e-base` on all 26 K apps) and
aligning (`k7an.py`) gives much smaller, uniform differences:

| class at matcher entry | functions | what differs (T = typed flip MIR, D = parent) |
|---|---|---|
| nop only | 11: bint next, cobint tokenize_stmt, ln2 main (the S3p7b "fold" is gone by then), tgnarly, tlmod, tlmul, tm1mu, tmodp2, tphi, tpihexb parse_block_arg, tstring | extra/missing nops, nop residue fields (t, im, lb), value numbers |
| nop + F | 8: catalan, cint, tarray main/test_many, tfreopen, tm, tpeepi highest_open, tsvbuf2 | INC: `const 1 t=0; binary + t=0 so=0` (D, deferred incdec) vs `t=2/34 so=2/34`; PCMP: pointer `==`/`!=` so 2 vs 18; a conversion typed 2 vs 34 |
| + explicit conversions | 9: fint, tarray ShowBinaryData, tforblk (20), tforsco (20), tpromo2, tpromo32, tptrarr, tstr, tvlaparm | T has `unary` widenings (t=4/2/34/36) that D leaves implicit (the consumer `arg`/`binary` extends by the definition type); char const t=1 vs 2; tpromo: D's u8 conversion carries the object tag (flag 512 + name) |
| spilled semantic kernels | tpeepi count_open, tpihexb visit_indices | INC only; the "exact-kernel" lives inside `mir_try_emit_spilled_scalar_cfg` (`dcc_mir_spilled_cfg.c:35370ff`, 67 semantic kernels), not in the generic code: this is the whole "K-internal growth" |

The `deferred_*` MirInsn fields differ too but **no kernel reads them** (`grep`: only `dcc_mir.c`); a view without them
is still byte-identical (measured), so they stay deletable.

| candidate | hand LOC / generated | soundness | silent disabling + census | deletion goal |
|---|---|---|---|---|
| **S1** hand re-key per kernel + shared index-map helper | 3-5 kLOC hand edits over 27 matchers (+2 spilled), up to 426 literal indices each | per kernel, by review + byte identity | a MIR change breaks a kernel (as today); perf rows catch it | clean end state (kernels speak the typed dialect) |
| **S2** rule-based canonical view (nop compaction, F/N canonicalisation) | ~400-800 LOC rules | needs, per rule, the deferred dialect's selection rule: which conversions were implicit depends on whether the *expression* involved a not-yet-replayed block local (tblkptr `*p -= x`: x is a parameter, its widening is skipped because `p` is block-local), nop residue fields matter (tforblk/tforsco/tstr reject a view without nop `lb`), value numbering | rules drift with the compiler | **rejected**: it re-implements the deferred typing rule over MIR, i.e. option (a) under another name |
| **S3 (chosen)** digest-gated recorded view: if the function's typed MIR is exactly a recorded T, the kernels see the recorded parent MIR D (rebuilt from T by a generated recipe: per-insn source index, value/index run maps, field overrides) | ~250 LOC C (digest, recipe applier, 2 hooks) + ~250 LOC generator + data (52 records; ~370 copy runs, ~880 overrides; 170 KB as probe text, ~20-40 KB run-encoded) | below | any change to T of a recorded function disables its view; the kernel app's perf rows regress loudly (x1.2-x200) and a record census test (each record fires on its app/config) names it; regeneration is mechanical (dump D from a parent build where the view fires, T from the new build, rerun the generator) | keeps nothing of the deferral alive: D exists only as data consumed by kernels; the view is transient (restored after the kernel emits, measured identical); `deferred_*` fields not needed |
| S4a typed lowering emits D where cost-free | - | - | - | rejected by S3p7b Q4 measurement (22 parent apps change) |
| S4b retire kernels | 0 | - | - | not possible: the generic code is 1.2x-230x slower on these rows |
| S4c re-key all kernels to a nop-free canonical form | S1 cost, every literal index | as S1 | as S1 | as S1 |

**Soundness of S3.** (1) The view fires only if `(name, count, next_value)` and a 64-bit FNV digest of every field of every
insn, the object table and the struct types (hashed by layout size, see below) equal a record (in a landed version: a
128-bit digest or a stored T fingerprint to make collisions irrelevant, plus `call_signatures` and the function flags in
the digest). (2) The recorded T_rec and D_rec are the flip and parent lowerings of the same source S_rec; both lowerings
are correct (the app's test passes on both trees), so T_rec == S_rec == D_rec semantically. For any program S' whose
function lowers to T' = T_rec: S' == T_rec == D_rec, and the kernel is sound for any context in which it accepts D_rec
(its existing parent assumption; it re-checks the context it relies on). (3) Defence in depth: every observed edit kind is
locally semantics-preserving: nop insertion/removal, value/index renumbering, dropping an integer widening whose consumer
extends by the definition type (the P2 argument, extended to `arg`/`binary`), a 16-bit increment typed 0 vs int/unsigned,
pointer `==`/`!=` typed int vs int|ptr, a char constant 0..127 typed char vs int. (4) The view is tried only after every
kernel rejected the real MIR, so on the parent it can only matter if a parent function's MIR equals a recorded flip T.

**Maintainability, honestly.** It freezes the old dialect as data in front of 27 app-specific kernels: a second layer of
exactness over kernels that are already exact. Its failure mode is the kernels' own (a MIR change disables it), its
recovery is mechanical (Sonnet), and it can be retired kernel by kernel later by S1 or by deleting kernels. Two traps found
and fixed in the prototype: (a) **per-configuration records**: runall builds through dccmake with `-ffloatio -flongio`,
which changes the MIR of 22 K functions (a plain-only table left 17 K apps regressing in the first gate, `gate-flipview.log`);
`-c` changes tm/tm1mu; the table now holds plain + perf + `-c` records (52); (b) **canonical digest**: struct type ids
shift with unrelated declarations; the raw digest failed `test_unused_aggregates_preserve_all_affected_app_code`
(prefix of 3 unused structs, `scripts/tests/test_mir_type_fingerprints.py`); hashing struct types by `type_size` fixed it
(unit PASS). `-gline` still differs for cobint/tstr, but only by extra `;@dcc-loc` records the flip emits (debug info, not
a kernel; no perf row).

## Q2. Prototype (G2)

Implementation (scratch, `view-only.patch`): `mir_kview_apply`/`mir_kview_restore` + digest in `dcc_mir_machine_emit.c`;
hook 1 in `mir_try_emit_scheduled_machine_cfg` (view only if no kernel accepted, restored afterwards: kernels see D, the
rest of the compiler T); hook 2 wraps `mir_try_emit_spilled_scalar_cfg` for the two spilled semantic kernels (a landed
version should wrap only the semantic-kernel chain). Recipes by `kvgen.py` from `vp-<cfg>`/`vf-<cfg>` dumps (catalan:
the parent accepts at its 2nd matcher call, `@1`).

Per kernel, plain record (T -> D insns, dropped typed insns, synthesized nops, overrides by field):

| function (class) | T->D | drop/syn | overrides | flip .mac == parent |
|---|---|---|---|---|
| bint next (N) | 414->412 | 2/0 | 1 | yes |
| tlmod main, tlmul main (N) | 432->431, 327->326 | 1/0 | 0 | yes |
| tsvbuf2 main (F PCMP + N) | 464->461 | 3/0 | 4 (so, lb, sc) | yes |
| tm main (F INC + N) | 387->386 | 1/0 | 3 (t, so) | yes |
| ln2 main ("R-fold" in S3p7b; nop at matcher entry) | 253->250 | 4/1 | 7 | yes |
| tpromo2 main (R) | 434->432 | 2/0 | 4 (tag mf/n, s1) | yes |
| tforblk main (R-conv, 20 widenings) | 718->698 | 20/0 | 92 (lb 32, s1/s2 20, t 14, so 7) | yes |
| tvlaparm smooth (R-conv) | 143->141 | 2/0 | 12 | yes |
| tptrarr step (largest regression, x7 cycles) | 96->94 | 2/0 | 5 | yes |
| tpihexb parse_block_arg + visit_indices (largest, x234 cycles) | 175->174, 150->150 | 1/0, 0/0 | 0, 6 | yes (visit_indices through hook 2) |
| tforsco main (largest MIR) | 1364->1344 | 20/0 | 114 | yes |
| all others: catalan, cint, cobint, fint, tarray x3, tgnarly, tm1mu, tmodp2, tpeepi x2, tphi, tpromo32, tstr, tstring | | | 0-56 | yes |

Configurations: all 26 K apps byte-identical to the parent in plain, perf (`-fstack-check -ffloatio -flongio`) and `-c`
(`kc/`); tfreopen keeps its S3p7b re-key (in flip.patch).

**Flip-tree gate** (`gate-auto.py s3p7e-proto S3p7e-flipview2 full`, `gate-flipview2.log`, `gate-flipview2.runall.log`,
row list `rows-flipview2.txt`): build, unit, diagnostics, known-bugs, diff-check, perf-rows, runall-nostack PASS;
runall-stack FAIL with **43 rows / 20 apps** (tblkcnv 2, tblkhide 2, tblkptr 3, tblkpv 1, tblktern 3, tblkword 3,
tc99scpe 3, tcmpval 2, tenumshd 2, terrno 1, tfixptr 2, tforhome 1, tfuzzcl6 2, tfuzzscp 2, tgenedge 4, tldhexx 2,
tpostcmp 2, tregdecl 2, tshlcnt 3, tswblk 1). `S3p7c/rowdiff.py gate-flip-p1g.runall.log` vs this: 133 -> 43, the 25 K
apps fixed, 43 rows identical, **0 new**. With the parked P2 (S3p7d: -tblkword 3, -tshlcnt 3, -tblktern 1): 36 rows.

**Parent neutrality** (`s3p7e-pview` = main + adapter + the same 52 records, flip OFF):
`rgsplit.py s3p7e-pview s3p7e-base` over tests + S3p1/cr,cr2,cr3,cr4 + S3p3a/cr + S3p6a/cr + S3p7c/mut,neg + S3p7d/gen,gen2,
modes plain/-g/-gline/-fstack-check/-fno-narrow/-c, `--stats`:
**13 749 of 13 750 files identical in all 6 modes** (`rg-pview2.log`, 950 s on local/mint/bee). The one exception,
`S3p6a/cr/perf1/pg02000.c` (a 282 KB stress mutant), flips between rc=1 and the per-file timeout on EITHER tree (this run:
the parent timed out in plain/-g/-fstack-check, the view tree in -gline; the earlier run of the first adapter version,
`rg-pview.log`, the opposite pattern; locally both give rc=1 in 7.5 s): timeout noise, not the adapter. No `.mac` line
changes anywhere else; `-g` (kernels off) and `-c` identical everywhere. The adapter cannot fire on the parent (no parent
function has a recorded flip digest) and the run confirms it.

Extrapolation: none needed, the full K set is measured. Cost for a landed version: ~250 LOC C (new module, e.g.
`dcc_mir_kview.c`), ~300 LOC generator (`scripts/kview-gen.py`, run-length data), a census unit test, generated data.

## Q3. Where the extra bytes come from (G3)

Method: matcher-entry MIR of the changed function of every G app (`gp/gf`, perf config `gp2/gf2`), `.mac` per function
(`fsz.py`), and an ablation (`gab.sh`, `gab2.sh`): the same view machinery applied from the first matcher entry on to the
whole selection (`DCC_S7E_KEEPALL`), with table g0 = the parent's MIR exactly, g1 = without object tags, g2 = without
INC typing. Twins (`tw1.c`): the same block-scope functions written with function-scope locals, compiled on both trees.

| family | rows/apps (flip, without P2) | root cause (evidence) | fix | LOC | parent regression risk |
|---|---|---|---|---|---|
| K-internal growth: tpeepi count_open (341->617 B), tpihexb visit_indices (447->1752 B) | 8 / 2 (inside the 90 K rows) | NOT generic code: a spilled-selector *semantic kernel* (`;@dcc.mir exact-kernel` marker 2->1 in both apps) rejects the typed loop increment (`binary + t=2/34` vs untyped) | the same view at the semantic-kernel dispatch (hook 2) | part of S3 | none (measured: rows gone) |
| conversions (arith/compare/arg/return/store/shift operand widening, u8 narrowing) | 31 / 13 (P2 covers tblkword, tshlcnt, 1 of tblktern) | the typed lowering emits explicit `unary` conversions that the deferred dialect leaves implicit; generic selectors turn them into extra moves/spills (tblkhide `hides_struct_parameter`: store+reload of the promoted value, `ld (ix-3),l ... ld l,(ix-3)`). Ablation g0 (parent MIR) restores the parent code exactly in tcmpval member_mod_block 87->79, tfixptr changed, tldhexx mark 75->63, tc99scpe, tblkptr sub_int 87->71, tblktern mod_sub, tforhome counter_in_block, tswblk loop_cases, tregdecl three_rows, tpostcmp scoped, terrno main; g1 (no tags) changes nothing there; g2 (typed INC) costs <= 3 lines (tforhome 3, tldhexx 1). Twins: the parent's own function-scope versions pay as much or more than the parent's deferred block code (hsp 18 vs 17 lines, sub 82 vs 69, uch 42 vs 31, mmb 79 vs 74, cnt 58 vs 45) | parent-visible "implicit conversion" canonical form: P2 generalised to binary/compare operands, arguments, returns and int->long, as a costed normalisation | ~150-250 | **measured adverse**: S3p7d's kinds 4+16 newly regressed calc, calcopt, tretnar (+50 nopeep cycles each; static model prefers the alternative); in hides_struct_parameter a conversion-free alternative already exists at the 2nd matcher call and is NOT better, so part of the gap is the deferred path's object-tagged assignment conversion (`mir_lower_ident_assignment_conversion`, flag 512, `dcc_mir.c:2603`) or nop placement; not zero-regression by construction |
| typed increments (INC) | inside the conv apps (tforhome, tldhexx, tpostcmp, terrno x6 so-fields, tenumshd for_uchar) | `binary + t=int so=int` vs untyped; generic selectors are better on the untyped form; tenumshd for_uchar (u8 loop counter, 33->48 lines) is decided before the matcher entry (g0 does not restore it: loop-narrowing proof) | selector parity for typed 16-bit increments | ~30-80 | unknown (parent function-scope increments are typed: every loop changes) |
| residual addr | 4 / 2 | tfuzzscp addr_of_addr: after P1g only nop placement differs (6 nops fewer) and shadow_union_array nop drift: generic selector nop sensitivity; tregdecl three_rows: one u8 conversion (conversion family) | nop-insensitive selection (unknown mechanism) / conversions | ? | unknown |
| constant placement / typing | 5 / 3 | tfuzzcl6 compare_wide_member: constant materialised at another point (S3p7b), not generated here; tpostcmp scoped + terrno main: conversion + INC (g0 restores both) | conversions / INC | - | as above |
| cycles only | 3 / 2 | tswblk loop_cases: conversions (g0 restores 97->90 lines); tblkcnv complement: conversions | conversions | - | as above |
| flip-only extra (not a row family by itself) | - | flip block code is 3-4 lines worse than the parent's *function-scope* twin (hsp_blk 21 vs 18, sub 85 vs 82, uch 46 vs 42, mmb 82 vs 79): a dead duplicate epilogue after a trailing scope `nop` (`dcc_mir_spilled_cfg.c` ~39775, also paid by the parent's block functions) and an initializer `const` without the object tag (uch: `mf=512 n=n` at function scope, untagged for `n#0#0`) | dead-epilogue removal is a pure parent win (bytes only); tag parity on the flip side | ~10 / ~20 | low / none on the parent |

Conclusion for G: one mechanism (explicit vs implicit conversions, plus typed increments) explains all measured G
functions except tfuzzcl6 (constant placement) and tenumshd for_uchar (decided before selection). A PARENT perf win can
recover them only by changing function-scope code generation everywhere (the parent pays the same cost there); that is a
real improvement in principle, but the only measured attempt (S3p7d P2b) regressed 3 parent apps, so "zero regressing
rows" is not established for any G family beyond P2. The ablation g1 variant that keeps folded conversions as in-place
nops (the P2 representation) crashed in the scratch KEEPALL mode: whether nop-vs-removal matters stays open.

## Q4. Payoff (G4)

`fuzzsplit.py <tree> CENSUS` (corpus + BLK1/BLK2, 3654 compiles each; `census-base.log`, `census-flip.log`,
`census-cmp.txt` by `cens.py`), parent vs flip (no view needed: the census is compile-side):

| machinery (plan ledger) | parent total/apps | flip total/apps | status after the flip |
|---|---|---|---|
| A1 `mir_ident_symbol` hidden branch | 19 082 / 418 | **0** | structurally dead: flip.patch replaces it (node->sym) |
| A1 `ident_hidden`, `hidden_sym` | 41 938 / 421, 8 908 / 422 | 33 607 / 421, 8 908 / 422 | alive |
| A2 `ast_expr_base_ident_unresolved` / `ast_types_deferred` (`base_unresolved`, `deferred_types_binary/cond`) | 78 456 / 948, 55 455 / 907 | 72 639 / 948, 46 984 / 906 | alive (-7..-15 %) |
| A5 `ident_type_int`, `sz_deferred_*` | 332 688 / 1052 | 273 251 / 1049 | alive (-18 %) |
| A13 `ast_unique_field_by_name` | 1 886 | 684 | alive (-64 %) |
| D.* MIR deferral flags (`deferred_operand_types`, `deferred_incdec_type`, `deferred_conversion_type`, `deferred_pointer_difference`, member) | 24 718 / 608 ... 434 / 233 | 3 608 / 376 ... 37 / 35 | alive (-64..-92 %) |
| M1 alias rewrite, M2 retype, M3 deferred sizeof, M5 `array_subscript`, M11 probe home | 26 811 / 657, 131 823 / 1137, 3 687 / 537, 6 990 / 825, 1 025 / 322 | unchanged or -21 % | alive |
| M6 repairs (`scoped_types`, `deferred_const_extend`, `widening`) | 2 366 / 520, 115 / 79, 11 / 10 | 687 / 337, 3 / 3, **0** | alive / alive / 0 on corpus (not structural) |
| M8 (`incdec`, `conversion`) | 909 / 387, 199 / 139 | 103 / 94, 92 / 72 | alive (-54..-89 %) |
| M5 `index_load_type` | 3 / 3 | **0** | 0 on corpus (not structural) |

Named machinery size on main (`funclen.py`): `mir_resolve_deferred_metadata` 1240 lines, `mir_repair_scoped_types` 273,
`mir_infer_indirect_pointee_types` 87, `mir_note_declared_symbol` 82, `mir_repair_overlapping_probe_home` 69,
`mir_repair_array_subscript` 63, `mir_repair_pointer_offset_scaling` 59, `mir_repair_operand_type` 56,
`ast_expr_base_ident_unresolved` 52, 20 smaller helpers: **~2.4 kLOC named**, plus the `deferred_*` fields and branches.

**What the flip buys.** Directly deletable with the flip: only the A1 `mir_ident_symbol` hidden branch (already replaced
inside the patch, a few lines). Everything else still runs because `s3p1_ident_sym` falls back to the old symbol for
identifiers without a usable record (`rec == 0`, CLONE, `s_incomplete`, barrier classes, enum, redecl, `K_BLOCKFN`) and
because the A-side deferral is decided in scan/speculative passes as well. The flip is a prerequisite (block locals get
their true type in most of the hot cases: D.* and M6/M8 repairs fall 54-97 %), not a deletion by itself. What blocks
the rest: binding the fallback classes at build (S3p6c), MIR binding through `AstNode.rec` before `find_sym` (S3p8), then
S4a-g (M1-M11), S5 (probes, M11). The K views do not block any of it: they only need the kernels' input dialect as data.

## Q5. Programme plan and verdict (G5)

| batch | scope / files | LOC hand / generated | flip rows removed | parent risk | model |
|---|---|---|---|---|---|
| P2 (parked, S3p7d) | costed store/shift widening fold | ~115 / 0 | -7 | 0 rows (gate PASS), 7 apps improve | Sonnet (ready) |
| KV1 kernel-view infrastructure, dormant | new `dcc_mir_kview.c` (digest incl. struct layout, call signatures, function flags; recipe applier; hook in `mir_try_emit_scheduled_machine_cfg`; spilled semantic-kernel chain factored into one function and hooked), `scripts/kview-gen.py`, `DCC_MIR_KVIEW_DUMP/REPORT`; test: record a view for a parent K function under `DCC_MIR_MACHINE_MUTATE` and check the kernel fires again with identical output | ~250 / ~300 (tool) | 0 (dormant) | none by construction; proof RG (as Q2) + gate | Sonnet with this report as the design (Opus not needed) |
| KV2 = flip + K records | flip.patch (S3p7a fixes, guards, tfreopen re-key), 52 generated records (plain, perf, `-c`), a census test that every record fires on its app/config | ~260 / data | -90 (measured) | the flip itself still changes the 20 G apps (43 or 36 rows): lands only together with the G decision | Sonnet |
| G | user decision: (B) re-record <= 36 rows in KV2; (C1) one Phase-0 probe of the implicit-conversion canonical form (+ INC parity, + dead-epilogue removal) on the parent; (Gv) records for the 20 G functions | (C1) ~200-300 | (C1) up to -36, unproven | (C1) measured adverse once (P2b: 3 apps) | (C1) Opus Phase 0, then Sonnet |

Agent runs: P2 1, KV1 1, KV2 1 (Sonnet); G: 0 under B or Gv, >= 2 under C1 (1 Opus probe + batches).

Verdict: **K = BOUNDED** (measured end to end, 90 of 133 rows, parent-dormant); **G = UNKNOWN, not bounded under the
zero-regression rule** (the only parent-visible fix measured so far regresses). Stop rule: KV1/KV2 and P2 are each
worth landing (KV2 cuts 90 rows); for G allow exactly one Phase-0 probe (C1) and accept it only if it cuts >= 10 flip
rows with 0 parent regressions after one exclusion round; otherwise stop and take option B (re-record the remaining
small G rows when the flip lands) or A (identity-only flip). Gv reaches zero rows mechanically but hides a real typed-path
cost behind recorded MIR for test apps; I recommend B over Gv.

## Bugs found, not fixed

none (pg02000.c `-gline`/`-fno-narrow` rc difference in the first RG is a remote timeout on a 282 KB stress file: both trees
give rc=1 in 7.5 s locally).

## Rule slips and tooling gaps

* One command contained an empty `python3 - <<'X'` heredoc (no file written); one `cp` of the gate's runall log into the
  probe directory (`gate-flipview2.runall.log`). `git diff > *.patch` and program-output redirects only otherwise; all
  source/probe files written with the create/edit tools or by generators (`kvgen.py`).
* Per-function dumps (`kd.sh`, `gab*.sh`) are sequential local single-file probes (26-30 compiles per configuration);
  no splitter keeps per-file outputs (same gap as S3p7b: a `--keep DIR` option for `rgsplit.py`).
* The scratch KEEPALL mode (whole selection on the recorded MIR) segfaults for 5 G functions (state sized from T before
  the matcher entry); it is not part of the proposal.
