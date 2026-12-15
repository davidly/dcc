# S3p7b Phase 0 report: can recognizer hardening make the S3p7a flip perf-neutral?

Base `a143ec68`. Worktrees (detached, uncommitted): `/home/dave/dcc-wt/s3p7b-base` (parent), `/home/dave/dcc-wt/s3p7b`
(hardening only, flip OFF: carries the tfreopen re-key below), `/home/dave/dcc-wt/s3p7b-flip` (flip + USE + is_view/F2/
assign-dest guard/struct skip, ported by hand from `probe/S3p7a/s7a.patch`; env `DCC_S7B` 1 = flip off, 4 = USE off,
5 = parent; plus the tfreopen re-key and env-gated scratch instrumentation `DCC_S7B_DUMP` (raw MIR) and `DCC_S7B_BT`
(backtrace of the first write into the scheduled-machine-cfg stream, `dcc_mir_stream.c` / `dcc_mir_machine_emit.c`)).
Probe artefacts: `~/dcc-plan/probe/S3p7b/` (`q3/` dumps + analysers, `q2/` reject probe, `rekey-tfreopen.patch`,
`gate-flip*.log`, `rg-hard1.log`, `d/r1-*.raw`).

## Verdict: NO-GO (zero regressing rows is not reachable with bounded, parent-neutral hardening)

| Gate | Result |
|---|---|
| G1 11 lost templates: cause + candidate fix | MET: 5 cause classes, each with a re-key fix; 1 prototyped (tfreopen: 3 LOC, byte-identical, -4 rows) |
| G2 hardening alone parent-neutral | MET for the prototype (RG + gate below); by construction for re-keys (they only add an accepted shape) |
| G3 flip + USE + hardening: zero rows or a bounded sized list | **NOT MET**: 149 rows left after the prototype; even with all 27 kernels re-keyed, 25 apps / 59 rows remain that are not recognizer problems |
| G4 drift classified (i)/(ii)/(iii) | MET: (i) 15, (ii) 0, (iii) 25 (of the 40 non-template apps) |
| G5 batch plan | given below for the K part; the G part has no bounded plan |

The previous hypothesis (11 templates + ~40 apps of generic register/regime drift after 1-insn shifts) is wrong in both
halves. Measured over all 51 regressed apps (per-function MIR + selector + .mac comparison, `q3/an-bf.txt`):

* **K group, 26 apps / 94 rows: a whole-function exact kernel is lost.** The 11 known templates plus **15 more apps whose
  kernel does not print `accept=`** (so `acc/` missed them): bint `basic-lexer`, cint `preprocessor`, cobint
  `cob-tokenizer`, fint `forth-lexer`, tgnarly `gnarly-runner`, tlmod+tlmul `wide-validation-runner`, tm1mu
  `mulmod-validation-runner`, tmodp2 `modp2-driver`, tpeepi `best-record`, tphi `wide-ratio-loop`, tpihexb
  `bounded-decimal-parse`, tpromo32 `promotion-print`, tptrarr `wraparound-bool-step`, tstring `narrow-string-workload`
  (+ tarray `endgame-binary-runner` and `array-main` besides `packed-record-runner`). 28 functions, 27 kernels, all of the
  same style (`mir.count != N`, a full per-index opcode table including nops, literal `mir.insns[N]` checks). These are
  fixable one by one by re-keying (precedent exists: `mir_endgame_scope_instruction`, `dcc_mir_machine_endgame.c:6606`,
  and the `scoped_orig` dual shape of `wide-string-call-runner`). Bounded in count, large in size (below).
* **G group, 25 apps / 59 rows: no kernel involved; the typed lowering is genuinely worse than the deferred one.** The
  deferred (untyped, repaired-later) path gives not-yet-replayed block locals optimisations that the typed path never had:
  no explicit widening before a store/shift (`storeind v,narrow` vs `unary widen` + `storeind`), `*&x` read as `x`
  (deferred special cases `mir_addressed_ident_deferred`, `dcc_mir.c:3423`, and the `*&x` repair at `:12537`), untyped
  (type 0) increments/compares, different constant placement. The flip moves block locals to the typed path, which is
  exactly what the parent already does for FUNCTION-scope locals: the function-scope twins already pay these costs
  (`q3/ad1.c`: `*&b10` in a block = 108 B on the parent, the same code at function scope = 533 B on the parent, the block
  form with the flip = 602 B; S3p7a pf1: block 34 insns, typed block 49 == function twin 48). Hardening a recognizer cannot
  fix this; only new typed-path optimisations can, and those change parent output (function-scope code) and break other
  index-exact kernels (measured below for the cheapest one: 22 of the 51 apps change on the PARENT).

Smallest alternatives (user's call): (A) stay identity-only: land only the neutral S3p7a step 1 (is_view, F2, assign-dest
guard; mode 5 is byte-identical) and keep `deferred_types` + the repair passes; (B) re-key the 27 kernels as parent-neutral
batches (recovers 94 of 153 rows, including every large one) and have the user accept re-recording the 59 small G rows
(+0.0 .. +7.5 %, all `t*` feature tests) when the flip lands; (C) a typed-path parity programme on the parent
(`*&x` folding, store/shift widening elision, type parity) as perf-win batches, each with its own kernel re-keys, before
the flip; not bounded (S3p7a's store-widening fold: fixes 1 app, newly regresses 7).

## Q1. Reproduction on `a143ec68`

`gate-auto.py /home/dave/dcc-wt/s3p7b-flip S3p7b-flip full` (previous worker; `gate-flip.log`, `gate-flip.runall.log`):
**153 regressing rows in 51 apps**, all other gate steps PASS; same count as S3p7a on `65b68aca`. Rows per app (mode
n/p = nopeep/peep, c/b = cycles/bytes, relative increase):

| group | apps (rows) |
|---|---|
| K, large | tpihexb (4: c +23 263 %, b +13..19 %), tptrarr (4: c +601..638 %, b +13 %), tlmul (4: c +142 %, b +5 %), tlmod (2: c +46 %), tsvbuf2 (4: c +40..47 %), tforblk (4: c +26..27 %, b +8 %), tarray (4: +12..20 %), tm1mu (4: +9..18 %), tforsco (4: +2..17 %), ln2 (2: b +15 %), tpeepi (4: +4..15 %), tmodp2 (4: +2..14 %), tvlaparm (4: +3..10 %) |
| K, small | catalan (4, b +8 %), fint (4, b +7..8 %), cint (4, b +5..6 %), tfreopen (4, +2..8 %), tstring (4, b +5..7 %), tpromo32 (4), tpromo2 (4), cobint (4), tm (3), tphi (3), tstr (3), bint (3), tgnarly (2) |
| G | tfuzzcl3 (4, +2..7.5 %), tgenedge (4, +2..6 %), tswblk (1, +3.5 %), tc99scpe (3), tfuzzclo (4), tfixptr (2), tblkword (3), tldhexx (2), tblktern (3), tfuzzscp (3), tfuzzcl7 (3), tblkptr (3), tfuzzcl5 (2), tblkpv (1), tblkcnv (2), tforhome (1), tshlcnt (3), tenumshd (2), tcmpval (2), tfuzzblk (2), tpostcmp (2), tregdecl (2), tfuzzcl6 (2), tblkhide (2, ~0 %), terrno (1, ~0 %) |

All 51 apps' raw `.mac` differ from the parent (`q3/b` vs `q3/f`, `dcc -I. tests/<app>.c`, same flags as runall's dcc step).

## Q2. The 11 lost templates

Method: `q3/dump.sh` (DCC_MIR_REPORT + MACHINE_REPORT + SELECT_REPORT, base and flip), `q3/an.py` (per function: insn and nop
counts, nop-free value-renumbered MIR equality, edit classes by alignment), `q2/rej.sh` (template-filtered reject reasons).
Every template first rejects at its shape check (`mir.count != N` or an opcode-profile check), except tfreopen (metadata).

| app / template (matcher) | first reject | base -> flip insns (nops) | what the flip changed | class |
|---|---|---|---|---|
| tfreopen `file-io-runner` (`validation_runners.c:3340`) | `:3098` metadata: MIR_BINARY must have `secondary_offset == 2` (insn 294) | 316 -> 316 (38 -> 38) | `fp2 != NULL` compare: operand type off2 2 -> 18; the deferred path typed the pointer compare as int | F (field) |
| tsvbuf2 `buffered-console-runner` (`:15605`) | `:15757` `mir.count != 461` | 461 -> 464 (76 -> 79) | same off2 2 -> 18 on `fp != NULL`, +3 nops | F + N |
| tm `memory-exercise-runner` (`:1573`) | `:1707` `mir.count != 386` | 386 -> 387 (117 -> 118) | `j += 1` const/binary type 0 -> 34 (unsigned int), +1 nop | F + N |
| tstr `wide-string-call-runner` (`:9379`) | `:9379` `mir.count != 711` | 712 -> 716 (346 -> 350) | 5 typed-vs-untyped, 1 conversion, 1 fold, +4 nops | N + R |
| ln2 `log-series-driver-schedule` (`numeric.c:7263`) | `:7284` `mir.count != 250` | 250 -> 253 (83 -> 88) | `const 10000; const 10; binary /` (base insns 110-112) folded to `const 1000`; +5 nops from typed constant conversions | R (fold) |
| tarray `packed-record-runner` (`aggregate_checks.c:3401`) | `:3517` `mir.count != 319` | 319 -> 321 (86 -> 92) | 2 folds, 3 type changes | R (fold) |
| tpromo2 `promotion-check-runner` (`endgame.c:12745`) | `:12761` profile (`mir_promotion_check_profile`) | 432 -> 434 (real 348 -> 295) | the typed block locals let 53 more insns constant-fold | R (fold) |
| tforblk `scope-block-runner` (`validation_runners.c:12284`) | `:12430` `mir.count != 698` | 698 -> 718 (real 376 -> 389) | 5 conversions, 11 constants, 6 folds, 7 type0 | R (conv) |
| tforsco `endgame-scope-runner` (`endgame.c:7444`) | `:7448` opcode profile | 1344 -> 1364 (real 646 -> 665) | 13 conversions, 7 constants, 3 folds, 13 type0 | R (conv) |
| tvlaparm `vla-smooth` (`aggregate_checks.c:9049`) | `:9108` `mir.count != 141` | 141 -> 143 | 2 conversions, 3 type0 | R (conv) |
| catalan `catalan-driver-schedule` (`numeric.c:6685`) | `:6780` `mir.count != 437` | 437 -> 439 (real 314 -> 320) | extra brfalse/phi/load/const (a typed conditional), 2 type0 | R (structure) |

Classes. **F** (a checked field holds the deferred path's quirk: int-typed pointer compare, untyped increment): 3 apps.
**N** (extra nops): the typed path lowers the integer constant operand of a block-local binary as `const(int)` + widening
`unary`, later folded to `nop` + `const(wide)`; the deferred path retypes the constant in place (raw MIR: `d/r1-5.raw` vs
`d/r1-0.raw`; in the kernels: `q3/nops.py tlmod main`, `bint next` show exactly that `nop` before `const` at every extra
position). **R** (real insns differ): constant folding that typed operands now allow (ln2, tarray, tpromo2), explicit typed
conversions (tforblk, tforsco, tvlaparm, tstr), structure (catalan).

Shape tolerance without changing what the matcher accepts on the parent: possible for all 11, because each matcher is
whole-function and app-specific (nothing else on the parent has the flip's shape; RG proves it per re-key):
F = accept the true type next to the quirk (2-5 LOC; prototyped for tfreopen, byte-identical output, see Q5);
N = a second count/opcode profile and an index map from profile index to current index (the `mir_endgame_scope_instruction`
pattern) applied to every literal index (40-430 refs per matcher, see census); R = the same plus accepting the folded or
converted operand shape and checking the emitter consumes the same values (ln2's emitter `numeric.c:9039` is index-free; the
fold changes which value carries `p`). "Skip nops" alone fixes none of the 11 (each also has F or R differences).

## Q3. The 40 non-template apps

Per-function comparison (`q3/an-bf.txt`, summary `q3/q3-summary.txt`, kernels resolved with `q3/bt.py` on the
instrumented flip binary in parent mode `DCC_S7B=5`, which is byte-identical to the parent on cint/tm/ln2):

| class | count | apps | mechanism |
|---|---|---|---|
| (i) lost exact kernel (same cause as the 11) | **15** | bint, cint, cobint, fint, tgnarly, tlmod, tlmul, tm1mu, tmodp2, tpeepi, tphi, tpihexb, tpromo32, tptrarr, tstring | scheduled-machine-cfg -> spilled-scalar-cfg in one function; 6 are pure nop drift (bint next +2 nops, tlmod +1, tlmul +1, tphi +1, tpihexb parse_block_arg +1, tstring main +9: MIR identical after dropping nops and renumbering values, homes identical), cint/tpeepi type0 only, the rest folds/conversions |
| (ii) regime shift after an otherwise identical MIR | **0** dominant | (3 functions, mixed sign: tfuzzscp shadow_union_array +83 B, tfuzzcl3 member_array_compare -156 B, tfuzzclo shared_member_arrays -78 B) | the generic selectors are nop/value-number sensitive, but this drives no app's regression |
| (iii) typed-path cost ("free ride" loss) | **25** | conv 13: tblkhide, tblkptr, tblkpv, tblktern, tblkword, tc99scpe, tcmpval, tenumshd, tfixptr, tforhome, tgenedge, tldhexx, tshlcnt; addr 7: tfuzzblk, tfuzzcl3, tfuzzcl5, tfuzzcl7, tfuzzclo, tfuzzscp, tregdecl; type 1: terrno; constant placement 2: tfuzzcl6, tpostcmp; cycles only 2: tblkcnv, tswblk | explicit conversion insns where the repair skipped them, address-taken block locals (`*&x`, `&p`) living in memory, typed instead of untyped ops; generic selectors (spilled/homed/hybrid) only |

Also tpeepi (`count_open`, 341 -> 617 B) and tpihexb (`visit_indices`, 447 -> 1752 B) have (iii)-type growth besides their
kernel, so re-keying alone will not clear their rows: in `visit_indices` the only MIR change is `d++` on a block-local
`uint16_t` (base: untyped `const 1` + `binary +`; flip: `type=34`), and the generic spilled-scalar-cfg selector emits 4x the
code for the typed form. The prior cint example ("1429 vs 1428 insns, a 1-insn shift changes the register regime") is a lost
`preprocessor` kernel (`scanners.c:11961`, 49 literal indices): the only differences are 2 type-0 -> typed insns
(`k#b15#0 += 1`) and one nop fewer.

Deep dives (representatives):

1. **cint `preprocess`** (i): base 9508 B by the preprocessor kernel, flip 20183 B by spilled-scalar-cfg; MIR edits `type0 x2`,
   nops 202 -> 201. Re-key = class F + N.
2. **bint `next`** (i, pure nop): 412 -> 414 insns, the two extra nops sit before `const type=4 10` and `const type=4 48`
   (`v * 10 + c - 48` with long `v`), the r1 mechanism. Kernel `basic-lexer` (`scanners.c:13098`, 41 indices).
3. **ln2 `main`** (template, fold): the flip folds `p = 10000 / 10` to `const 1000` (typed long block local); the kernel
   expects the runtime division; 426 literal `mir.insns[N]` references in the matcher.
4. **tfreopen `main`** (template, F): one field (off2 of a pointer compare). Re-keyed in 3 LOC, byte-identical (Q5).
5. **tblkword** (iii conv): 8 functions, each `storeind v6,v7 mem=4` (int into long) becomes `unary widen` + `storeind`,
   selector moves spilled-scalar-cfg 397 B -> hybrid-homed 482 B. Same as S3p7a pf1; function-scope code already pays it.
6. **tfuzzclo `addr_deref_block`** (iii addr): `if (1 > (*&b10))`: parent 112 B, flip 606 B; twin `q3/ad1.c`: block 108 B,
   function scope 533 B on the parent; flip-only (`DCC_S7B=4`) 602 B, USE-only (`DCC_S7B=1`) 108 B.
7. **tshlcnt** (iii conv): 19 functions, a shift count converted by an explicit `unary` before the shift.
8. **tpromo32 `main`** (i, fold): real insns 512 -> 432: the flip folds 80 insns, yet the lost `promotion-print` kernel makes
   the app bigger and slower.

## Q4. Option (a): emit the deferred shape from the typed lowering

Where the shape changes: every difference starts at one point, the block-local identifier's AST type becoming true
(`ast_expr_type_for_sizeof` AST_IDENT, `dcc_ast_build.c:208`: `n->sym` from USE or `ast_ident_symbol` from the flip), which
switches MIR from the deferred dialect (untyped insns, `deferred_operand_types`, `mir_addressed_ident_deferred`, the
conversion repair) to the typed one. Both halves do it independently (S3p7a: flip only 73 rows, USE only 135 rows; ad1:
flip only = full cost). There is no single extra insn to remove: the 11 differ in five ways (field quirks, nop placement,
folds, conversions, structure).

Prototype of the smallest principled source change for the commonest class, N (`flip-dcc_mir-with-alite.diff`, reverted):
in `mir_lower_conversion` (`dcc_mir.c:2555`) retype a just-emitted small integer constant in place instead of emitting a
conversion (what the deferred repair does). Diagnostic dumps of the 51 apps:

| tree | apps whose .mac equals the parent |
|---|---|
| flip + a-lite | 2 / 51 (terrno, tlmod) |
| parent (flip off, `DCC_S7B=5`) + a-lite | 29 / 51: **22 apps change on the parent** (bint, catalan, cint, cobint, fint, ln2, tarray, tenumshd, tforblk, tforsco, tfreopen, tfuzzscp, tlmul, tm, tm1mu, tphi, tpihexb, tptrarr, tstr, tstring, tsvbuf2, tvlaparm) |

With a-lite the function-scope kernels break instead (bint `load_file`/`split_lines`/`sym_find`, cint `load_file`/`next`,
cobint `load_file`/`trim`/`upcase`, fint `load_file`/`upper`, catalan `is_zero`, tstr `wcslen`, tpihexb `main` lose
scheduled-machine-cfg): the function-scope kernels are tuned to the typed nop placement, the block-scope kernels to the
deferred one. Any global source fix trades one set for the other; a fix restricted to former block locals reproduces the
deferred dialect (constant retyping, nop placeholders after deferred binaries, int-typed pointer compares, untyped increments,
skipped store widenings, the `*&x` special case), i.e. keeps `deferred_types` and the repair passes alive under another name.
**(a) is not a bounded option and conflicts with S3p6c/S3p8**; not measured by gate beyond this (a gate would only add
parent rows).

## Q5. Option (b): re-key a recognizer

Prototype (`rekey-tfreopen.patch`, in `s3p7b` and `s3p7b-flip`): `mir_file_io_instruction_metadata`
(`dcc_mir_machine_validation_runners.c:3096`) accepts `secondary_offset == TYPE_INT|TYPE_PTR` next to `2` for MIR_BINARY.
Flip + re-key: tfreopen `.mac` byte-identical to the parent; gate 153 -> **149 rows, exactly the 4 tfreopen rows gone**
(`gate-flip2.log`, diff of the row lists). Widening risk: the matcher still requires the 316-entry opcode table, 30+
call/ABI checks; on the parent the relaxed check is reached only for this function (RG below).

Size of the rest (matcher bodies only, `q3/ksize.py`; helpers not counted):

| kernel | lines | literal `insns[N]` | | kernel | lines | literal |
|---|---|---|---|---|---|---|
| log-series (ln2) | 429 | 426 | | best-record x2 (tpeepi) | 451 | 219 |
| catalan-driver | 523 | 355 | | vla-smooth | 314 | 207 |
| wraparound-bool-step (tptrarr) | 216 | 180 | | buffered-console | 409 | 177 |
| memory-exercise (tm) | 490 | 112 | | packed-record | 559 | 105 |
| gnarly | 364 | 102 | | wide-ratio-loop (tphi) | 152 | 92 |
| file-io | 456 | 82 | | mulmod-validation | 201 | 64 |
| preprocessor (cint) | 234 | 49 | | bounded-decimal-parse | 152 | 47 |
| basic-lexer (bint) | 226 | 41 | | forth-lexer (fint) | 161 | 33 |
| wide-validation (tlmod/tlmul) | 233 | 23 | | cob-tokenizer | 142 | 16 |
| modp2-driver | 149 | 7 | | narrow-string-workload | 242 | 6 |
| scope-block, endgame-scope, promotion-check, endgame-binary, array-main, wide-string, promotion-print | via helpers | profile functions | | | | |

Estimate: F-only 2-5 LOC (tfreopen; cint, tpeepi are type0-only plus at most one nop); N 40-120 LOC each (profile + index
map + mechanical index rewrite, the endgame-scope pattern); R 100-300 LOC each, close to a second matcher for tpromo2,
tpromo32, tforsco, tforblk, fint (-26 real insns). Total roughly 3-5 kLOC over 27 kernels, each its own app as the test.
ln2 itself: count/profile 250 -> 253, index map for 426 references, accept `const 1000` for base 110-112: ~120 LOC + the
generated rewrite. Not prototyped further: (b) cannot touch the G group, which alone decides G3.

## Q6. Perf with the best option, and the hardening alone

* Flip + USE + fixes + tfreopen re-key: gate `S3p7b-flip2` full: all steps PASS except the perf check: **149 rows** (the
  153 minus tfreopen's 4; no new row). Projection with all 27 kernels re-keyed and byte-identical: at least the 25 G apps /
  59 rows remain, plus whatever (iii) growth tpeepi/tpihexb keep. No bounded compensation exists for those (Q4, and S3p7a's
  store-widening fold: 153 -> 167 rows).
* Hardening alone on the parent (`s3p7b` = parent + re-key, flip OFF): `rgsplit.py s3p7b s3p7b-base S3p7b-hard1` over
  tests + S3p1/cr, cr2, cr3, cr4 + S3p3a/cr + S3p6a/cr, modes plain/-g/-gline/-fstack-check/-fno-narrow/-c (11072 files x 6
  modes, local/mint/bee, 702 s, `rg-hard1.log`): **1 DIFF, `S3p6a/cr/mut1/m001288.c gline err`, which is parent
  nondeterminism, not the re-key**: the parent itself prints the line-125 E1002 diagnostic once or twice under `-gline`
  (7 of 20 runs with that path give `1 error(s)`, on both trees; captured as `gaps/S3p7bx340.c`). `.mac` identical
  everywhere. `gate-auto.py /home/dave/dcc-wt/s3p7b S3p7b-hard1 full`: **PASS** (perf rows unchanged; `gate-hard1.log`).
  So G2 holds for the hardening approach: a re-key is output-identical and perf-neutral on the parent.

## Q7. Plan

Recommended (needs the user's decision between A, B, C):

* **S3p7b1 (only if B or C is chosen): kernel re-keys on the parent, parent-neutral.** One batch per 3-5 kernels, grouped by
  file: (1) F-class: file-io (done), buffered-console, memory-exercise, preprocessor, best-record (2 matchers), with a shared
  "alternate profile" helper in `dcc_mir_machine_emit.c`; (2) N-class: basic-lexer, wide-validation, wide-ratio-loop,
  bounded-decimal-parse, narrow-string-workload, wide-string-call; (3) R-class, one batch each for the big ones: log-series,
  catalan-driver, packed-record + endgame-binary + array-main, scope-block, endgame-scope, promotion-check, promotion-print,
  vla-smooth, gnarly, mulmod, modp2, cob-tokenizer, forth-lexer, wraparound-bool-step. Proof per batch: `prove.py --type
  refactor` (RG byte-identical over tests + S3p1/cr..cr4 + S3p3a/cr + S3p6a/cr in plain/g/gline/stk/nonarrow/c, perf zero
  change), plus a flip-tree check that the app's `.mac` is byte-identical to the parent. Tests: none new (each kernel's app
  is a perf row). Risk: a wrong index in a remap silently changes nothing on the parent (RG passes) but fails to restore the
  flip; the flip-tree identity check catches it. ~3-5 kLOC total, mostly generated index maps. Files:
  `dcc_mir_machine_validation_runners.c` (file-io, memory-exercise, buffered-console, wide-string, scope-block, gnarly),
  `dcc_mir_machine_numeric.c` (catalan, log-series, wide-validation, mulmod, modp2, wide-ratio-loop),
  `dcc_mir_machine_aggregate_checks.c` (packed-record, vla-smooth, best-record, array-main), `dcc_mir_machine_endgame.c`
  (endgame-scope, promotion-check, endgame-binary), `dcc_mir_machine_scanners.c` (preprocessor, basic-lexer,
  bounded-decimal-parse), `dcc_mir_machine_interpreter_runners.c` (cob-tokenizer, forth-lexer),
  `dcc_mir_machine_float_recursion.c` (wraparound-bool-step), `dcc_mir_machine_runtime_runners.c` (narrow-string),
  `dcc_mir_machine_call_runners.c` (promotion-print), plus a shared profile/index-map helper in `dcc_mir_machine_emit.c`.
* **S3p7b2 = rebase the S3p7a flip/USE/fixes**: only after the user accepts the 59 G rows (B) or after C has made them
  neutral; oracle evidence as in S3p7a (0 REGRESSION), `prove.py --type fix`, appended perf rows for the 8 new tests.
* **C (typed-path parity, before the flip)**, each a perf-win batch on the parent with its own kernel re-keys: P1 `*&x`
  read/update as `x` for non-escaping locals (7 G apps; also helps function-scope code: ad1 `fun` 533 B -> ~108 B),
  P2 store/shift-count widening elision (13 G apps; S3p7a's fold is the starting point and newly regressed 7 apps), P3
  untyped-vs-typed parity in the generic selectors (terrno, tpostcmp, tpeepi, tpihexb). Unbounded: every step changes
  parent output and needs re-keys of whatever kernels it breaks.
* What the flip enables for deletion: nothing yet, verified only dynamically. With flip + USE, `mir_ident_symbol` still
  resolves by name first (`find_sym`), and the deferral (`ast_types_deferred`, `ast_expr_base_ident_unresolved`,
  `deferred_operand_types` and the repair passes in `dcc_mir.c`, `mir_addressed_ident_deferred`) still runs for every
  record-less or barrier identifier (S3p7a Q5: `A5.ident_type_int` -13 % only). No deadcode build was run: no code is
  removed by this phase, and a static gc-sections report cannot show behaviourally dead branches. Deletion candidates for
  S3p6c/S3p8 once MIR binds block locals through `AstNode.rec` (`mir_ident_symbol` returning the record's live Sym before
  `find_sym`): `mir_addressed_ident_deferred`, `mir_deferred_conversion_type`, `mir_deferred_bool_argument_type`, the
  `deferred_operand_types`/`deferred_incdec_type`/`deferred_conversion_type`/`deferred_pointer_difference` repair branches,
  `hidden_sym`/`A1.mir_ident_symbol_hidden`; each must be shown dead by the deadcode build in the batch that orphans it.

## Tooling gap

No splitter keeps per-file outputs, so per-function MIR/selector diagnostics for the 51 apps were taken with sequential
single-process probe scripts (`q3/dump.sh`, 102 compiles of ~0.1 s each, plus `q2/rej.sh`, `q3/bt.py`); they compare
nothing themselves (the comparison is the offline `an.py`). A `--keep DIR` option for `rgsplit.py` (keep the `.mac`/`.err`
of DIFF tasks) would cover this.

## Bugs found, not fixed

* `~/dcc-plan/gaps/S3p7bx340.c` (copy of `probe/S3p6a/cr/mut1/m001288.c`), kind: nondeterministic diagnostics. Symptom:
  under `-gline` the parent reports the `unsupported initializer expression` error of line 125 sometimes twice
  (`2 error(s)`) and sometimes once (`1 error(s)`), run to run, same binary and arguments. Expected: a stable diagnostic
  list. Reproduce: `cd /home/dave/dcc-wt/s3p7b-base; for i in $(seq 20); do ./dcc -I. -I/home/dave/dcc-plan/probe/S3p6a/cr/mut1
  -gline /home/dave/dcc-plan/probe/S3p6a/cr/mut1/m001288.c -o /dev/null 2>&1 | tail -1; done | sort | uniq -c` (5-7 of 20 runs
  `1 error(s)`); plain and `-g` are stable (2 errors); with the copy's own path the rate falls to 0/20, so it depends on the
  argv/stack layout (an uninitialised read is the likely cause; a sanitizer run would pin it). Not a clang-vs-dcc difference,
  so `chk.sh` does not apply. Not reduced further.

## Rule slips

Read-only `python3 - <<EOF` once to tabulate the row list (no file written). `cp` to create the gap file (a verbatim copy
of the corpus mutant) and `git diff > *.patch` / command `> log` redirects for program output only. The previous worker's
slip (a heredoc on `dcc_s3p1.c`, redone with the edit tool) is in `handoff-sonnet.md`. All source and probe files were
created/edited with the create/edit tools; `git apply` for the re-key patch. Note the tstr matcher checks
`mir.count != 711` while the DCC_MIR_REPORT dump shows 712 (the matcher runs after a later normalisation step); the
counts in the Q2 table are the dump's.
