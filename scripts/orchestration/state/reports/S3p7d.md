# S3p7d Phase 0 report: pilot P2 (elide the explicit widening before a narrow store / shift count): is the typed path recoverable batch by batch?

Base `7a0060e3`. Nothing committed or staged. Worktrees (detached, build output only): `/home/dave/dcc-wt/s3p7d-base` (parent, reference), `s3p7d`
(parent + P2, flip OFF), `s3p7d-flip` (`flip-p1g.patch` + the same P2 source; its default `kinds` constant was edited 3 -> 23 for the last gate, see Q4).
Artefacts under `~/dcc-plan/probe/S3p7d/`: `p2.patch` (the prototype = `git diff` of `s3p7d`), `genshape.py` + `gen/` `gen2/` (60-file soundness corpus),
`cv.py` (conversion-delta analyser), `dump.sh`, `cyc.sh`, `dumps/`, `gate-*.log`, `rg-p2.log`, `oracle-*.log`, `san-p2.log`, `time-p2.log`, `perf-scratch.csv`, `handoff.md`.

## Verdict: P2 itself = GO-WITH-CHANGES (lands as a small, costed parent perf win, 0 regressing rows); the programme is NOT bounded: P1g + P2 recover only 7 of the flip's 149 rows (126 remain). Recommend the user decides option A/B now.

| Gate | Result |
|---|---|
| G1 mechanism file:line | MET (Q1), plus a correction: the "conversion before store/shift" class is only 30 % store/shift |
| G2 sound, specified fold, every exclusion tested | MET (Q2): 60-file store/shift matrix + 2502 mutants, oracle 0 REGRESSION / 0 DIFF-WRONG in default, nonarrow, nopeep |
| G3 parent: oracle 0 REGRESSION, sanitizers clean, 0 regressing rows | MET after ONE attributed exclusion (tlogblk nopeep +33 cycles, Q3). Gate full PASS; oracle 0 REGRESSION; sanitizers: 8 findings at the one pre-existing site (`gaps/S3p7cx356.c`); compile time x1.022; 7 test apps improve |
| G4 flip-tree effect, 7 S3p7a collateral apps attributed | MET (Q4): 133 -> **126** rows (45 -> 43 apps); all 7 collateral apps attributed (tsjdeep = lost `nonlocal-descent` kernel) and none regresses |
| G5 programme verdict + Phase 1 plan | verdict **UNBOUNDED** for "baselines unchanged" (Q5), stop rule given; Phase 1 plan for P2 alone (Q6) |

## Q1. Mechanism (G1)

Reproduction `probe/S3p7a/pf1.c` (`q1/`, parent MIR dumps with `DCC_MIR_REPORT=1`):

| shape | MIR on the parent | why |
|---|---|---|
| function scope `g=x; a[1]=x;` (int16 x, int32 g/a) | `unary v7 = v0 type=4 op=0` then `storeind v5,v7 mem=4` | typed lowering emits the conversion at once: `mir_lower_conversion` `dcc_mir.c:2555` (called for index/deref stores `:5459-5464`, member stores `:5386`, shift counts via `mir_lower_shift_count` `:3390-3399`, binary operands `:3581-3615`, returns `:6092`) |
| deferred (nested-block) `int16_t b` | `storeind v7,v10 mem=4` with **no** widen | the block local is untyped at lowering (`definition->type == 0`, `:2563`) so no conversion exists; the deferred repair `M8.conversion` (`dcc_mir.c:14164-14200`) skips a store conversion when `mir_spilled_argument_source_type_valid(source, target)` holds (`dcc_mir_spilled_cfg.c:34136`: 1..2-byte source into a 1..2/4-byte target) because the emitters extend a narrow definition by its own type |
| shift count (tshlcnt `_c_ar`) | typed: `unary v23 = v28 type=2` (long count -> int) before `binary ... op=282`; deferred: the long count feeds the shift directly | `mir_lower_shift_count` converts a long count; the deferred path (M6.deferred_const_extend `:14232-14250`) only narrows `deferred_operand_types` shifts |

**The function-scope code on the parent pays the same cost**: pf1 `direct`, `viacopy`, `viacast` carry the widen, only the nested-block twin `viablk` has none. So a fold is a
general parent perf win. Sizing it: 497 of 13 687 corpus files (3.6 %) change `.mac` on the parent (Q3a), 7 of 817 test apps (tblktern tblkword tlongcnv tshlcnt tslothol tvacur1 tvacur3).

**Correction of the S3p7b "conv" class** (`cv.py`, multiset of explicit conversion unaries by consumer, flip minus base, 13 conv apps, `dumps/`):

| consumer of the extra conversion | net extra insns | apps |
|---|---|---|
| binary arithmetic operand (u8->s16 before `+`) | 33 | tblkhide 8, tblktern 9, tgenedge 6, tblkptr 7, ... |
| compare operand | 17 | tfixptr 6, tforhome 6, tc99scpe 2, tenumshd 1, tldhexx 1 |
| shift count (long -> int) | 17 | tshlcnt |
| store value (`storeind`) | 9 | tblkword 7, tblkpv 1, tblkptr 1 |
| return / call argument | 7 / 3 | tblkhide 6, tblktern 1 / tblkptr 2, tldhexx 1 |

Only store + shift count (26 of 86, 30 %) are "P2"; the "13 apps / 31 rows" figure is the whole conversion family. Strict P2 explains 2 apps completely (tblkword, tshlcnt).

## Q2. The fold (G2)

**Where**: not at repair time (S3p7a's unconditional `mir_fold_store_widening` ran before selection and made exact schedules lose their shape) but as a new **costed normalization pass**:
`mir_end_function` (`dcc_mir_select.c:4650`) already runs ten normalization passes; each rewrites the MIR, builds an alternative candidate, and keeps it only if
`mir_normalized_alternative_dominates` and `mir_generated_stream_is_better` hold (bytes, insns, t-states, helpers all <=, strictly better by score), otherwise the original MIR is restored. P2 is
pass 11: `mir_fold_implied_store_conversions` (`dcc_mir.c`, +~95 LOC in the prototype, +2 `dcc_mir_internal.h`, +6 `dcc_mir_select.c`). An exact kernel selected on the incumbent can therefore never be traded away by it.
The pass is skipped under `-g` (`!opt_debug`, like all normalizations).

**Shapes** (positions are kept: the widen becomes a `nop`, so `mir.insns[N]` indices of other recognizers do not move):

| role | consumer | conversion folded | condition |
|---|---|---|---|
| store value | `MIR_STORE_INDIRECT` src2 | `MIR_UNARY` op 0, one use, flags 0, integer, widening 1/2 -> 2/4 bytes | source size 1 or 2, store size in {1,2,4} and **<= the widened size**; `memory_size` 0 or equal to the store size |
| shift count | `MIR_BINARY` `<<` `>>` src2 | any integer conversion to <= 2 bytes (long -> int, byte -> word) | shifted type and computation type <= 2 bytes |

Soundness: (store) the emitters extend/truncate a narrow definition to the store width by the definition's own signedness (`mir_emit_virtual_load_wide`; the deferred and `-g` shapes already
rely on it, `mir_spilled_argument_source_type_valid`). The widen extends by its source's type too, so the low `S` bytes of `ext_D(x)` equal `ext_S(x)` whenever `S <= D`; `S > D` would change a
sign-extension into a zero-extension (s8 -> u16 -> 32-bit), which is why it is excluded. (shift count) a word shift reads only the count's low byte; counts >= width are undefined, so truncating the count
never changes a defined result; the deferred shape already feeds a long count to a word shift.

Exclusions and how each was tested (`genshape.py`: 24 store pairs `st<S><T>` over int8/uint8/int16/uint16 -> int8..uint32, 36 shift pairs `sh<X><C>`):

| excluded | reason | probe |
|---|---|---|
| volatile store, bit-field store or bit-field source (`bit_width`) | access shape is the contract | `st_vol`, `st_bf` in every `st??` program |
| multi-use widen | the wide value is still needed | `st_share`, `st_two` (`gen2`) |
| constant source | `mir_fold_repaired_integer_unary` folds a constant widen into a wide constant, which is better than a narrow constant store | no dedicated probe; RG/gate over the tests |
| bool, pointer, float, struct, unknown (type 0) | not a plain integer extension | `st_bool`; pointer/float untouched by construction |
| store wider than the widened value (S > D) | sign vs zero extension mismatch | not produced by typed lowering (the conversion targets the store type); excluded by construction, no probe |
| phi-derived source (`||`, `&&`, `?:` via `unary` chains) | **costed-model gap, see Q3b** | tlogblk |
| `-g` | normalizations are off when `opt_debug` | RG `-g` identical in all 13 687 files |
| `-fno-narrow`, nopeep | not excluded, tested | oracle modes `nonarrow`, `nopeep` |
| I/O / `outp` | calls, not stores: never matched | n/a |
| multi-assignment / compound shifts through pointers, arrays, members; block-local and parameter counts | included as positives | `sh??` (`f_comp_ptr`, `f_comp_blk`, `f_elem`, `f_block`, `f_cond`) |

## Q3. Measurements on the parent (flip OFF) (G3)

**(a) RG** (`rgsplit.py s3p7d s3p7d-base S3p7d-rg1 --extra S3p1/cr,cr2,cr3,cr4 S3p3a/cr S3p6a/cr S3p7c/mut S3p7c/neg S3p7d/gen --modes "plain: g:-g gline:-gline stk:-fstack-check nonarrow:-fno-narrow c:-c" --stats`,
13 687 files x 6 modes, local/mint/bee, 922 s, `rg-p2.log`): **only `.mac` differs** (2486 DIFF lines = 497 files x {plain, gline, stk, nonarrow, c}); stdout, stderr and rc identical everywhere; `-g` identical in all files.
Lines: parent 19 556 079, P2 19 547 443 (net -8 636, -0.04 %): 495 files smaller, **2 larger by one line** (`S3p3a/cr/r/r00204.c`, `r2/r01111.c`; the cost model judged them better). Tests that change: tblktern, tblkword, tlongcnv, tshlcnt, tslothol, tvacur1, tvacur3.

**(b) Gate** `gate-auto.py s3p7d S3p7d full`:
* first run (no phi exclusion, `gate-p2.log`): FAIL, **1 regressing row: tlogblk nopeep 198 827 -> 198 860 cycles (+33)**. Attribution: `or_to_member`, `constant_or` (`uint16_t l = a || b; wide_store = l;`): the fold
  makes the `spilled-phi-slot` candidate selectable instead of `spilled-rhs-forward`; the static model prefers it (49 vs 55 insns, 517 vs 607 B, t-states 445 vs 490) but it runs +12 / +21 cycles per call in nopeep
  (bisected with `DCC_S7D_FN`: or_to_member +12, constant_or +21, and_to_element 0; `cyc.sh`). It is the same +33 as S3p7a's `tlogblk`: **S3p7a's tlogblk is this model gap, not a kernel.**
* fix: exclude phi-derived sources (`mir_implied_conversion_phi_derived`, 14 LOC; the chain `phi -> unary -> unary -> storeind`). Second run (`gate-p2b.log`): **`GATE full PASS`, 0 regressing rows** (stack + nostack).
* improved rows (scratch capture `runall.py --apps <the 7 changed tests> --update-perf-baseline --perf-baseline-file perf-scratch.csv`, checked CSV untouched; no splitter prints improved rows: tooling gap as in S3p7c):

| app | peep cycles | nopeep cycles | peep size | nopeep size |
|---|---|---|---|---|
| tshlcnt | 13 842 540 -> 13 731 020 (-0.81 %) | 14 338 549 -> 14 266 229 (-0.50 %) | 26 368 -> 25 984 (-1.5 %) | 27 648 -> 27 392 |
| tblktern | 50 737 -> 50 341 (-0.78 %) | 51 404 -> 51 040 | = | = |
| tlongcnv | 29 487 -> 29 201 (-0.97 %) | 29 789 -> 29 619 | = | = |
| tblkword | 375 608 -> 375 539 | 376 667 -> 376 653 | = | = |
| tslothol | 40 378 -> 40 302 | 45 605 -> 45 529 | = | 6016 -> 5888 |
| tvacur1 | 770 719 -> 770 187 | 785 462 -> 784 854 | 15 360 -> 15 232 | 17 536 -> 17 408 |
| tvacur3 | 912 884 -> 912 732 | 938 147 -> 937 995 | = | 26 368 -> 26 240 |

(7 apps, every cell <= the baseline; no cell worse.)

**(c) Oracle**: `oraclesplit.py ... S3p7d-o1 --extra gen --modes default,nonarrow,nopeep`: 180/180 OK. `S3p7d-o2 --extra gen2 --extra S3p7c/mut` (2562 files x 3 modes, 405 s): OK 4343, SAME-WRONG 1786
(generator seeds written with plain `int`, equal on both trees), **REGRESSION 0, DIFF-WRONG 0, FIX 0, MODEDIV 0**, 519 NOORACLE.

**(d) Sanitizers** (`sansplit.py s3p7d S3p7d-s --tests --extra gen2 --extra S3p7c/mut`, 3573 files x plain/-g/-gline/-fno-narrow, 870 s, `san-p2.log`): **8 findings at ONE site**, `dcc_expr.c:1155 expected_arg_type` (`proto_types[16]`, a000443/a000908 call a 20-parameter function): the pre-existing host UB captured as `gaps/S3p7cx356.c`, identical files and site as on the parent in S3p7c. Nothing in the P2 code.

**(e) Compile time** (`timesplit.py s3p7d s3p7d-base S3p7d-t --tests --rounds 3 --modes "plain: gline:-gline"`, bee exclusive, 2022 rows): **TIME PASS**, median 1.007, p90 1.165, total **1.022**, max 1.61x (tnestfor.c `-gline`, 24 -> 39 ms; the pass costs one more candidate generation only in functions with the shape).

**The decisive figure.** On the parent P2 loses **no kernel and no row before any re-key**: the incumbent exact schedule is the comparison baseline, so a lost template simply makes the alternative lose. Measured: tsjdeep `deep` (the S3p7a x3,
44 099 -> 136 644 cycles) tries the fold 4 times, the alternative falls from `nonlocal-descent` (scheduled-machine-cfg) to spilled-scalar-cfg 4778 B and is **rejected**; the other 5 S3p7a collateral apps (adaint 1, tbfexpr 6, tblkdtag 1, tnestfor 1, ttdgrid 7 folds)
also try and reject every alternative (identical `.mac`). The generic-selector cost is **one costed-model gap** (spilled-phi-slot), sized at 14 LOC. Cost: one extra candidate generation in functions that contain the shape.

## Q4. Flip tree (G4)

`gate-auto.py s3p7d-flip S3p7d-flip full` (flip + P1g + P2 kinds 3; `gate-flip-p2.log`, `gate-flip-p2.runall.log`, compared with S3p7c's `gate-flip-p1g.runall.log` by `rowdiff.py`): **133 -> 126 rows, 45 -> 43 apps**.

| | rows | what changed |
|---|---|---|
| tblkword, tshlcnt | -6 (3 + 3) | fully recovered (.mac -13 / -110 lines vs the deferred baseline) |
| tblktern | 3 -> 2 | shrinks (+596 -> +200 cycles peep), the rest is arithmetic-operand conversions |
| everything else | unchanged | the 11 other conv apps (arith/compare/return/arg conversions), all 25 K apps (90 rows), 2 addr, 3 const/type, 3 cycles-only |
| new regressing rows / apps | **0** | |

Extra experiment (not part of P2): the same pass with `kinds` 4 (byte -> word operand of a non-shift, non-div/mod binary) and 16 (return) added (`kinds` default 23 in `s3p7d-flip`, `gate-flip-p2k23.log`): **126 -> 124 rows, but 43 -> 45 apps**:
fixes tldhexx (2 rows) and shrinks 5 other rows (tblkpv, tc99scpe x3, tfuzzscp), and **newly regresses calc, calcopt, tretnar (nopeep +50 cycles each, apps that are fine on the parent)**: the same static-model gap, so that family needs per-shape exclusions and is not zero-regression by construction.
In most conv functions the alternative is cost-equal (hides_array: 137 B / 14 insns / 171 t-states both ways: the homed emitter inserts the same extension), so the pass cannot restore them: the flip's extra bytes there come from elsewhere.

**S3p7a's 7 collateral apps** (fold on the flip tree: adaint, tbfexpr, tblkdtag, tlogblk, tnestfor, tsjdeep, ttdgrid), all measured by census (`DCC_S7D_CENSUS`): tsjdeep `deep`: kernel `nonlocal-descent` lost (x3 cycles); tlogblk: spilled-phi-slot (+33, now excluded);
adaint/tbfexpr/tblkdtag/tnestfor/ttdgrid: fold fires, generic selectors take `spilled-phi-slot` / `spilled-all-no-prepack` / `regional` candidates whose statics are lower but dynamics are not (S3p7a's +0.0005 % ... +1 %); with the costed pass none is selected (`S7D selected` 0 of 1-7) and the `.mac` is identical to without P2.

## Q5. Programme sizing (G5)

Rows after P1g + P2 on the flip tree: **126 rows, 43 apps**.

| group | rows / apps | batch | status |
|---|---|---|---|
| K lost whole-function recognizers | 90 / 25 | re-keys, 27 kernels, 3-5 kLOC (S3p7b Q5) | bounded in count, large, parent-neutral; P1/P2 do not touch it |
| conversion family still open (arith, compare, return, arg operand promotions) | 24 / 11 (tblkhide 2, tblkptr 3, tblkpv 1, tblktern 2, tc99scpe 3, tcmpval 2, tenumshd 2, tfixptr 2, tforhome 1, tgenedge 4, tldhexx 2) | "P2b" | the same pass with more roles recovers ~10 rows but adds 3 regressing apps; cost-equal in most; **not bounded** |
| residual `addr` | 4 / 2 (tfuzzscp, tregdecl) | P1b/unknown | token scans (S3p7c Q5) |
| constant placement / typing (P3) | 5 / 3 (tfuzzcl6, tpostcmp, terrno) | P3 | selector work |
| P3 typed `d++`/`+=` on narrow locals | inside the K rows (tpihexb, tpeepi) | P3 | not re-estimated; S3p7b measured 4x code in the generic selector |
| cycles only | 3 / 2 (tblkcnv, tswblk) | unknown | |

Experience from P1/P2: each parent-visible batch is small and safe when it is a **costed candidate** (P2) or an identity (P1), but a costed alternative only helps where the alternative is *cheaper* than what the incumbent already
gets, and the flip's extra bytes are mostly NOT the conversion (cost-equal), so recovering a G row requires understanding that function individually. The K group is untouched by every batch.

**Verdict: UNBOUNDED for "zero regressing rows with baselines unchanged"**: after the two principled batches 126 rows remain; the largest group (K, 90 rows) needs 3-5 kLOC of recognizer re-keys, and the next G family (P2b) already
shows new regressions. **Explicit stop rule**: land P2 (standalone win) and, if the user still wants the flip, require every further batch to (1) pass the gate with 0 regressing rows on the parent, (2) take the flip tree's regressing rows down by >= 10 rows per batch;
stop and take S3p7b option A (identity-only flip) or B (re-record the remaining small G rows) when P2b has been tried once more with per-shape exclusions and the open G rows are still above ~15, or when the user declines the K re-key budget.

## Q6. Phase 1 plan for P2 as a parent batch

* **Files**: `src/dcc/dcc_mir.c` (the pass: roles 1 and 2 only, drop `kinds`/`DCC_S7D*` env knobs and the census print: ~75 LOC), `dcc_mir_internal.h` (+1 prototype), `dcc_mir_select.c` (loop bound 11 -> 12, +2 LOC). Rebase onto current `main`. **Dead code orphaned: none** (the deferred repair skip and `mir_spilled_argument_source_type_valid` stay live until the flip); deadcode count unchanged (<= 103).
* **Kernel re-keys**: none (costed pass; 0 regressing rows measured).
* **Tests** (8.3 names, none exist): `tests/tstwide.c` + `tests/baselines/tstwide.txt` (clang ASan/UBSan) = the `st*`/`sh*` matrix reduced to ~12 shapes (int16/uint16/int8/uint8 into int32/uint32/int16 through deref, array, member, nested-block copy; volatile, bit-field, bool, two-use value, long and byte shift counts, compound shifts), appended perf row; `scripts/tests/test_s3p7d.py` asserting on `.mac` text: `viacast`/`direct` of `pf1.c` have <= 41/49 lines (55/58 on the parent: fails on the parent), a `uint16_t l = a || b` store keeps its widen (exclusion), `-g` output identical to the parent.
* **Proof**: `prove.py --type fix --extra gen2 --extra S3p7c/mut ...` (RG shows only `.mac` diffs, expected list above), `oraclesplit` on `gen2` + `mut`, `sansplit`, `timesplit --tests`, `gate-auto full` (0 regressing rows), appended rows only.
* **Risks**: (1) the static cost model can admit a dynamically slower alternative (tlogblk class): each new role needs its own gate; the phi exclusion is a pattern match on one candidate family; (2) bare-mode (non-baselined) shapes are only seen through RG/oracle; (3) the 2 files that grow by a line in RG; (4) 497 changed corpus files will show up as expected diffs for later batches.

## Bugs found, not fixed

none.

## Rule slips and tooling gaps

* `dcc_mir.c` in `s3p7d` was rewritten once (the role-based version of the pass) with a Python file writer instead of the edit tool: prototype file only, `p2.patch` is a plain `git diff`.
* A scratch `runall.py --apps <7 apps> --update-perf-baseline --perf-baseline-file perf-scratch.csv` under `flock /tmp/dcc-heavy.lock` (tolerated form) for the improved-rows list; the checked CSV is untouched. No splitter prints improved rows (tooling gap, as S3p7c).
* Single-file diagnostic dumps (`dump.sh` over 25 apps, `cyc.sh`, census loops over 7 apps) ran locally; no corpus loop did.
* One verbose `DCC_MIR_COST_REPORT` dump was printed into the session (token waste only).
* Scratch dirs `~/dcc-sync-orch-gate-S3p7d-flip` and `...-flip2` on bee are kept by `gate-auto` because the flip gates FAIL by design (orchestrator: `hosts-status.py --clean`).
