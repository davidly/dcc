# S3p7c Phase 0 report: pilot P1 (fold `*&x` to `x` on the typed path): can the typed path be made as good as the deferred one, batch by batch?

Base `a143ec68` (probe worktrees stay there; main is `95857076`, tests/tvastruc.c only). Nothing committed or staged.
Worktrees (all detached at `a143ec68`, build output only): `/home/dave/dcc-wt/s3p7c-base` (parent, reference), `s3p7c` (parent + P1g),
`s3p7c-flip` (S3p7b flip + USE + guards + tfreopen re-key + P1g), `s3p7c-v2` (alternative fold, Q2). A scratch worktree `s3p7c-ins` (parent +
one `fprintf`, Q1 census) was removed after use; its diff is `probe/S3p7c/ins.patch`. Patches: `probe/S3p7c/p1g.patch` (**the proposed fold**,
+25/-1 in `src/dcc/dcc_ast_build.c`), `p1.patch` (predecessor's prototype without the va_start guard), `p1v2.patch`, `flip-p1g.patch`. Artefacts:
`probe/S3p7c/` (`q1/` MIR dumps, `q2/` repros, `neg/` + `negprobe*.txt` diagnostics matrix, `oracle-*.tsv/log`, `rg-p1g.log`, `gate-*.log`,
`san-*.log`, `an-*.py` analysers, `mutd/` the 2183 changed mutants, `seeds/` their seeds, `sw/` the 447 SAME-WRONG sources the oracle kept).

## Verdict: GO-WITH-CHANGES for landing P1 alone; the programme is NOT shown to be bounded (UNKNOWN until P2 is probed), and P1 is only 11 % of the flip's 149 rows

| Gate | Result |
|---|---|
| G1 mechanism with file:line | MET (Q1) |
| G2 sound specified fold, every exclusion tested | MET (Q2): 53-program diagnostics/rc matrix, 0 diagnostic or rc differences vs the parent (after the va_start guard) |
| G3 parent: oracle 0 REGRESSION, diagnostics unchanged, sanitizers clean, 0 regressing rows | PARTLY: diagnostics unchanged (RG: 12 rc diffs, all parent-fatal/unsupported -> compiles; 4 message-number diffs); gate full PASS, 0 regressing rows, 12 improved cells in 4 apps; sanitizers: 1 finding, identical on the parent (`gaps/S3p7cx356.c`). Oracle: **2 REGRESSION files, both pre-existing parent bugs unmasked** (x352, x354, repros captured) and 1 named collateral: kernel `pointer-condition-main` lost in bare (non `-ffloatio`) mode, tptrcnd +36 % bytes, **not in any perf row** (re-key sized in Q3/Q6) |
| G4 flip-tree effect measured | MET (Q4): 149 -> **133** rows (45 apps); 5 of the 6 real `*&x` apps recover, tfuzzscp partly |
| G5 programme verdict + Phase 1 plan | verdict UNKNOWN (Q5); plan Q6 |

Honest answer to the user's question: P1 is a sound, 26-line, parent perf win and it is the right shape of change, but it removes only
16 of the flip's 149 regressing rows. What remains is **K 90 rows / 25 apps** (index-exact kernels, S3p7b's 3-5 kLOC re-key programme) and
**G 43 rows / 20 apps** (13 apps / 31 rows of conversion-before-store/shift = P2, 2 constant-placement, 1 typing, 2 cycles-only, 2 residual
`addr`). P2 touches every function-scope store, which P1 does not (P1's whole parent footprint is 6 test apps in 13 600 files); P2's
only earlier probe (S3p7a) fixed 1 app and regressed 7. So "zero regressions with the baselines unchanged" is not demonstrated reachable.

## Q1. Mechanism on the parent (G1)

Reproduction (`q1/ad1.c`, parent `a143ec68`): `if (1 > (*&b10))` with `uint32_t b10 = (int32_t)-41` is **108 B** as a block local (function
`blk`) and **533 B** as a function-scope local (`fun`) (`DCC_MIR_SELECT_REPORT` `generated-bytes`: blk spilled-scalar-cfg 108, fun hybrid-homed-scalar-cfg 533;
`q1/ad1.mac`); with P1 blk stays 108 B and `fun` becomes **50 B** (homed-scalar-cfg, the compare of two constants folds to `return 0`, `q1/ad1-p1.mac`).

| layer | where | what it does |
|---|---|---|
| token pre-scan | `dcc_func.c:1359-1405` `scan_function_body_ident_counts`, `mark_ident_addr_taken` `:1119` (called `:1383`) | any `& ident` (only `(` `)` between) sets a per-function, by-name `addr_taken` flag; read through `local_name_address_taken_in_function` `:1271` by ~20 consumers (`dcc_mir.c:1098,1108,1966,5937,5960,6008,8551`, `dcc_ast_capture.c:291`, `dcc_ast_stmt_meta.c:73`, `dcc_ast_support.c:2923`, `dcc_mir_spilled_cfg.c:6198,6490,6726,32607`). Same idea for globals: `dcc_global_scan.c:129-134` `record_addr_taken` counts. Both over-approximate (`*&x` and `a & b`). |
| AST build, parent | `dcc_ast_build.c:1306-1326` `p_unary_operand` | already folds `*&x` in two cases: a pointer object at the 2-level type limit (`:1312`) and an **unresolved nested-block local** (`symbol == NULL`, `:1320`). This is why block locals "get `*&x` for free" on the parent. Resolved (function-scope) locals are not folded. |
| MIR lowering, typed | `dcc_mir.c:4912-4920` (`&x` -> `mir_lower_lvalue_address`, `MIR_ADDRESS` emitted `:3111`; register objects diagnosed `:3105`), `:3144-3158` (`*&x` lvalue: retype the address), `:4925+` (`*` -> `MIR_LOAD_INDIRECT`) | the pair stays `address v5 = b10; loadind v6 = v5` (`q1/ad1-mir-base.txt`, `fun`) |
| which pass keeps `x` in memory | `dcc_mir.c:1344,1362` `mir_scalar_object_has_address_escape` / `mir_filter_address_taken_scalar_objects`: after lowering **any** `MIR_ADDRESS` of a scalar object (1-4 bytes, non-pointer) makes it an escaped memory object; `dcc_mir_spilled_cfg.c:4150` `mir_object_address_taken` is the same test for promotions | no promotion to a value, so `store b10 ; loadind` is never folded: the compare of two constants is not folded either (533 B) |
| deferred (block-local) special cases | `dcc_mir.c:3423` `mir_addressed_ident_deferred` (callers `:3446`, `:3509`, `:3676`: compound/incdec lowering uses type 0); repair `:12438` `mir_repair_scoped_types`, `*&x` branch `:12537-12554` (+ the 2-level case `:12556-12564`) | repairs the type of the address/load afterwards |

Reachability census (instrumented parent `s3p7c-ins`, one `fprintf` in `mir_addressed_ident_deferred`, `rgsplit` over tests + all private
corpora + the 2503 mutants, plain and `-g`, 13 574 files x 2 modes: stderr compared with the parent): **0 hits** (`rg-ins2.log`:
`RG PASS`). So `mir_addressed_ident_deferred` and its three call-site branches are already dead on the parent (the `symbol == NULL` fold at
`dcc_ast_build.c:1320` removes every input it could see); the repair branch `:12537` is live (a first instrumentation of both branches,
`rg-ins.log`, printed in 1397 of the 13 574 files, tfuzzblk 9, tfuzzclo 16, tfuzzscp 25, tfuzzcl3 3, tfuzzcl7 2, tregdecl 2; it is not
specific to `*&x`, it also serves the index/sum chains of block pointers) and stays live until block locals get symbols.

## Q2. The fold (G2)

**Where: AST build, `p_unary_operand` (`dcc_ast_build.c`, beside the two existing folds).** Return the identifier node when `*` is applied to
`&ident`. Rationale against the architecture goal: (a) the parent already folds the same pair there for unresolved block locals, so P1 only
removes an asymmetry (resolved vs unresolved), (b) the pair disappears before any MIR pass sees it, so there is no repair, no new MIR
pattern and no deferral; (c) with the flip, block locals acquire symbols and the `symbol == NULL` fold stops firing: P1's rule is exactly what
keeps `*&x` folded there (Q4), after which the `:12537` repair is orphaned; (d) C11 6.5.3.2p3: `*&E` is E, neither operator is evaluated, so
the fold is the language rule and cannot differ from writing `x`.

Proposed predicate (`p1g.patch`): `symbol != NULL && !is_register && !is_array && !is_vla && !is_funcptr && storage != SC_FUNC &&
!type_is_struct_object` (scalar integer/float/pointer objects), plus a counter (`ast_deref_address_folds`) that `va_start` compares around its
second operand so `va_start(ap, *&last)` still gets the parent's error (see vas rows). 26 changed lines (+25/-1).

Exclusions and evidence (`neg/n*.c`, run by `negprobe.py` over parent vs P1g, plain and `-gline`; `negprobe-p1g.txt`: **NEG-DIFFS 0**; clang
oracle `oracle-neg.log`: 18 valid programs OK on both trees in default/nonarrow/nopeep, 0 REGRESSION, 0 DIFF-WRONG, 9 SAME-WRONG = same
wrong/rejected on both):

| case | handling | probes |
|---|---|---|
| `register` object | not folded: `&x` reaches `mir_lower_lvalue_address`, "cannot take address of register object" unchanged | reg1-4: rc 1/1, stderr identical, .mac identical |
| array / VLA | excluded (decay and `sizeof` untouched) | ar1, ar2, asg3: identical |
| struct / union object | excluded | st1, st2, un1: identical |
| function designator, function-pointer variable | excluded | fn1-3: identical (`(*&fp)(7)` stays the parent bug x350) |
| `T **x` (2 pointer levels) | existing fold `:1312` unchanged | pp1 |
| volatile | folded: one read/write of `x` either way | vol1: oracle OK |
| bit-field, enum constant, `*&5`, `&*&5`, `*&(a+b)`, string, typedef, label, undeclared | not matched (operand not a resolved identifier) or rejected earlier by `ast_reject_address_of_rvalue` | bf1, enm1, lit1, lit2, rv1, str1, tdf1, lbl1, und1, und2: identical |
| other `&x` uses in the function | this occurrence folds; token flag stays, so `x` stays a memory object when it really escapes | mix1: oracle OK |
| bare `&x`, `&*&x`, `*&*&x` | `&x` still lowers to `MIR_ADDRESS`; the pairs cancel inside out | ptr1, dbl1: oracle OK |
| const (not enforced by dcc) | same acceptance as the parent | cst1-3 rc 0/0 |
| static initialisers, `case`, array dimensions, `_Static_assert`, bit-field widths | same diagnostics | gin1-5, cas1-2, arr1-2, sa1: identical |
| `va_start(ap, *&last)` / `(*&last)` / not-last | **without the guard P1 accepts them** (the fold makes the operand an identifier, like `(last)`, which the parent accepts); with the counter guard identical to the parent | vas1,2,4 |
| `sizeof(*&x)`, float, parameter, `+=`, `++` | folded | sz1 identical, flt1, prm1 oracle OK |

Alternative probed (`s3p7c-v2`, `p1v2.patch`, with the va guard): fold every non-register object (one-line predicate). It additionally **fixes
four parent bugs** (`gaps/S3p7cx350.c` `(*&fp)(7)` miscompile; `x352` `char *p = *&arr;` wrong code; `x353` `p = *&arr;` valid C rejected;
`x355` `(*&stack2)[sp2++] = v` in an inline function runs away), but changes one invalid program (`*&a = 0` on an array: parent accepts, v2
reports `E1002`, rc 0 -> 1, `neg/nasg3.c`). Measured on the mutants (`oracle-v2.tsv`, `meta-v2.txt`, `an-lines-v2.txt`): oracle FIX 52 (P1: 46),
REGRESSION 3 rows in 1 file (P1: 6 rows, 2 files: a000706 is fixed, a002398 = x354 remains), DIFF-WRONG 81 (84); output equals the seed's in 5209
rows (P1 5200); but equal-to-seed `.mac` size only 65.8 % (P1 65.5 %), so **the exclusions are not what limits the fold's code quality**.
Not recommended inside P1 (rule 9: unrelated bugs are captured, and an rc change on an invalid program is a blocking category); a small
separate batch ("P1b: arrays/struct/function designators") if the user wants those four bugs gone.

## Q3. Measurements on the parent (flip OFF)

**(a) RG** (`rgsplit.py s3p7c s3p7c-base S3p7c-rg2 --extra S3p1/cr,cr2,cr3,cr4 S3p3a/cr S3p6a/cr S3p7c/mut S3p7c/neg --modes "plain: g:-g gline:-gline stk:-fstack-check nonarrow:-fno-narrow c:-c" --stats`;
13 627 files x 6 modes, local/mint/bee, 923 s, `rg-p1g.log`). `.mac` differs only in programs that contain `*&x`: tests **tfconv,
tfuzzblk, tfuzzcl7, tmirlife** (all modes, smaller: -56, -214, -47, -12 lines), **tptrcnd** (5 modes; +3128 lines in plain, see below),
tptrrhs (`-gline` only); 2183 of the 2503 generated mutants; 11 of the 53 `neg` programs. **No difference in any file of the six private
corpora (about 10 060 files)** (the one nondeterministic `S3p6a/cr/mut1/m001288.c -gline` diag, `gaps/S3p7bx340.c`, did not show in this
run). Direction over all 13 627 files in plain mode (`an-stat-p1g-plain.txt`): 1851 rc0/0 files shrink (-210 729 lines), 163 grow (+13 939
lines; median +0.5 %, p90 +2.3 %; they are mutants where the parent got lucky, see (b)), 12 rc 1->0.

Diagnostics and return codes (the blocking category), every one of the 17 stderr/rc differences classified (`errrc-all.txt`, `classify-plain.txt`):

| files | parent | P1g | classification |
|---|---|---|---|
| 11 mutants (a000042 076 389 589 690 772 853 1033 1047 1688 1796) | `dcc: fatal: MIR emission is required`, rc 1 | compiles, rc 0 | **parent bug on valid C** (`gaps/S3p7cx351.c`): an inline function whose parameter is read as `*&a` called with a constant argument leaves an `opaque` MIR insn (`DCC_MIR_REPORT`: `opaque v = type=18 ast=8`, the same insn in all 11); P1 removes the `&a`. Oracle: **10 of them FIX** (parent CE, P1 equal to clang in default/nonarrow/nopeep); a001047 compiles but then runs away for another reason (x355, below) |
| a000667 (tvlaisle mutant) | `E1002 unsupported for statement`, rc 1 | compiles | parent rejects valid C (`(*&grid)[row][column]` on a pointer-to-VLA parameter); oracle **FIX** |
| a001452 (tvatyp mutant) | `E0001 va_start needs the last named parameter` | **with the guard: identical** (without: rc 1 -> 0) | the guard in `p1g.patch`; probes vas1/2/4 |
| a000135 a001052 a001143 a001489 | `function 'F0' is too large ... 141006 MIR instructions` | same text, 141005 | the instruction count in the message moves by the folded insns; both fatal |
| m001288 `-gline` | nondeterministic (x340) | same | parent, not P1 |

No program that the parent accepted is rejected, no accepted-but-wrong shape is introduced (metamorphic proof in (b)).

**(b) Oracle** (`oraclesplit.py s3p7c s3p7c-base S3p7c-o --extra probe/S3p7c/mutd --modes default,nonarrow,nopeep`; `mutd` = the 2183
changed mutants, run with P1 before the va guard, which only affects `va_start`; `oracle-mutd.log/tsv`):

| class | default | nonarrow | nopeep | total |
|---|---|---|---|---|
| OK | 1299 | 1300 | 1303 | 3902 |
| FIX (parent wrong, P1 right) | 17 | 17 | 12 | 46 |
| SAME-WRONG | 443 | 442 | 444 | 1329 |
| DIFF-WRONG | 28 | 28 | 28 | 84 |
| REGRESSION | 2 | 2 | 2 | 6 |
| MODEDIV (default vs nopeep) | 0 | 0 | 18 | 18 |
| NOORACLE files | | | | 394 |

SAME-WRONG is large (1329) because the seeds are generator programs written with plain `int` (16-bit on dcc, 32-bit on clang), so the clang
oracle is not the reference for them. **The program the parent builds from the seed is**: a mutant is its seed with `x` replaced by `*&x`.
So the seeds were run through the same oracle (`oracle-seeds.log`, ORACLE PASS, 2181 files) and `meta.py` compares signatures
(`meta-p1.txt`): over 5367 (mutant, mode) rows, of which 5255 have a deterministic seed reference, **P1 output == parent output on the seed in 5200
rows (98.95 %)**, the parent's mutant output in 5091. P1 matches and the parent does not in 112 rows (72 WRONG, 36 compile errors, 3 OK, 1
timeout), i.e. P1 repairs 112 rows; the parent matches and P1 does not in **3 rows (one file, a000706)**; both differ from the seed in 52
rows (18 files). Every mismatch file (19) was reduced with `occdd.py` (delta debugging over the set of `*&` wraps; 9-11 predicate runs each):

| file(s) | cause | classification |
|---|---|---|
| **a000706** (tpostinc mutant; the only P1-attributable row set; oracle REGRESSION) | single wrap `char *p = (*&ac);` where `ac` is an array (not folded): the **parent miscompiles `char *p = *&arr;` followed by `(*p)++`** (`gaps/S3p7cx352.c`, `q2/r4.c`: clang `old=t new=u`, parent garbage). The parent only worked because the other wraps (`*&p`, `*&c`) made `p`/`c` memory objects; P1 removes them and unmasks the array bug | pre-existing bug unmasked (v2 fixes it) |
| **a002398** (oracle REGRESSION) | wrap `(*&n)` where a global `n` is read **before** a later `int n[8]` in the same function: `n` resolves to the later local (garbage, address dependent). The plain form `r = n;` already gives garbage on the parent (`gaps/S3p7cx354.c`, `q2/r6.c`); the parent's `*&n` path happened to read the right object | pre-existing bug (name resolution), P1 == seed |
| a000467 a001417 a001410 a001526 (DIFF/SAME-WRONG) | same x354 family (seed already wrong; outputs are stack-address dependent) | pre-existing |
| a000225 a000289 a000963 a001210 a002044 a002078 | compile error on BOTH trees (`*&a` where a for-init/enum-shadowed name; "external declaration expected near 'while'"); seed compiles | pre-existing, unchanged by P1 |
| a001378 a002045 (tcapmbr, tfixptr mutants) | `incompatible integer to pointer assignment`: `p = *&array;` (`gaps/S3p7cx353.c`) | pre-existing (arrays excluded; v2 fixes) |
| a001047 (tinlinfb mutant) | parent: fatal (x351); P1: compiles, program runs away: wrap `(*&stack2)[sp2++] = v` of a global array in an inline function (`gaps/S3p7cx355.c`, `q2/r8.c`; v2 fixes) | pre-existing |
| a000543 a002020 a002090 | both trees OK, seed is the wrong one | the mutation hides a seed bug |
| a001761 | tlog `-nan` vs `nan` print | pre-existing |

MODEDIV (18 rows in nopeep) are the same x352/x354 files. The oracle's literal "0 REGRESSION" is therefore not met (a000706, a002398),
but both are demonstrated parent bugs with captured repros, and the metamorphic result shows P1's output equals the parent's output on the
un-mutated program wherever the parent itself is deterministic.

`neg/` oracle (`oracle-neg.log`): 18 valid forms OK on both trees x 3 modes, 0 REGRESSION, 0 DIFF-WRONG, 9 SAME-WRONG (identical failures).

How close is P1 to "the typed path equals the plain path"? `an-lines.py` (seed line count vs mutant line count from the RG STAT lines,
2288 mutants with compilable seed and mutant): **parent 259 (11.3 %) compile to exactly the seed's size, P1 1499 (65.5 %)**; parent: 1830
bigger (median +35 lines, max +22 133), P1: 520 bigger (median +7, max +384). The residual 34.5 % is **not** the exclusions (the v2 fold, which
has none, reaches 65.8 %). Suspects, not attributed per mutant: the token pre-scan address-taken facts that survive the AST fold
(`mir_filter_address_taken_scalar_objects` skips pointers and only covers MIR objects; the AST-level consumers of
`local_name_address_taken_in_function` `dcc_ast_capture.c:291`, `dcc_ast_stmt_meta.c:73`, `dcc_ast_support.c:2923` and the global scan
`dcc_global_scan.c:129` still see `&x`; tfuzzscp's pointer `q5` is a measured example), and the parent bugs above. The 163 rc0/0 files that grow
(`an-stat-p1g-plain.txt`) are the opposite case: the parent's `*&x` accidentally made a variable a memory object and a selector regime came out
smaller than for the plain program (a001391: the parent's single `*&acc` wrap compiles to 3087 lines, the seed and P1 to 3445).

**(c) Perf.** `gate-auto.py /home/dave/dcc-wt/s3p7c S3p7c-g full`: PASS (build, unit, diagnostics, known-bugs, diff-check, perf-rows, runall
stack + nostack, 65 s, `gate-p1g.log`): **0 regressing rows**. Improved rows (scratch baseline: `runall.py --apps <the 16 test apps that
contain `*&x`> --update-perf-baseline --perf-baseline-file probe/S3p7c/perf-scratch.csv`, diffed against the checked CSV, which is
untouched):

| app | peep cycles | nopeep cycles | peep size | nopeep size |
|---|---|---|---|---|
| tfuzzblk | 213 059 -> 207 764 (-2.49 %) | 217 224 -> 211 692 (-2.55 %) | 6016 -> 5248 (**-12.8 %**) | 6784 -> 6016 (-11.3 %) |
| tfconv | 57 463 -> 57 067 (-0.69 %) | 58 039 -> 57 491 (-0.94 %) | - | 6144 -> 6016 (-2.1 %) |
| tfuzzcl7 | 166 281 -> 165 788 (-0.30 %) | 169 905 -> 169 297 (-0.36 %) | - | 7936 -> 7808 (-1.6 %) |
| tmirlife | 52 486 -> 52 266 (-0.42 %) | 57 022 -> 56 782 (-0.42 %) | - | - |

(12 improved cells, 4 apps; 12 other apps unchanged; no cell got worse.) The parent value of P1 is small and local, as expected for a
construct that appears in 15 of 817 apps.

**Collateral (named, sized).** One kernel is lost: `pointer-condition-main` (`dcc_mir_machine_aggregate_checks.c:7740-8096`, keyed on
`mir.count != 2451`, a 2451-character opcode profile `mir_ptr_condition_opcodes` `:6061`, 65 literal `mir.insns[N]` and an index/constant
table). tests/tptrcnd.c `main` contains `(*(&wp))->...` pointer-to-struct reads, P1 changes its MIR, the template rejects at `shape`:
bare compile (no `-ffloatio`) `main` 3115 -> 6243 lines; `dccmake dcc-floatio=false dcc-flongio=false` COM **9984 -> 13 568 B, 145 180 ->
205 103 cycles** (nopeep 10 112 -> 15 104 B). With the perf-baseline flags (`-ffloatio -flongio`) the kernel already rejects on the parent
(`semantic-signature`), the `.mac` is identical and **no perf row changes**: the loss is invisible to the gate and visible to RG, which is
exactly the class of collateral each P-batch will have. Re-key: an alternate opcode profile + index map for this one function, estimated
100-200 generated LOC (S3p7b's N-class pattern), parent-neutral, one app. Alternative: accept the bare-mode loss (the app is a test and
the mode is not baselined): that needs the user's explicit decision because it is a visible regression.

**(d) Sanitizers** (`sansplit.py s3p7c S3p7c-s --extra mutd --extra neg`, 2236 files x plain/g/gline/nonarrow, `san-p1g.log`): 8 findings at
**one** site, `dcc_expr.c:1155 expected_arg_type` (`proto_types[arg_index]`, index 16 of `int[16]`) in a000443/a000908, which call a 20-parameter
function. Identical on the parent (`san-base-2.log`, same site, same files, 4 modes): pre-existing host UB, captured as
`gaps/S3p7cx356.c` (confirmed by `sansplit.py s3p7c-base ... --hosts bee`, `san-x356.log`). Nothing in the changed code.

Compile time: not measured (one `ast_ident_symbol` lookup per `*&x`; `timesplit.py` is for the batch).

## Q4. Flip tree (G4)

`gate-auto.py /home/dave/dcc-wt/s3p7c-flip S3p7c-flip full` (flip + USE + S3p7b guards + tfreopen re-key + P1g; `gate-flip-p1g.log`,
`gate-flip-p1g.runall.log`; compared with S3p7b's `gate-flip2.runall.log` by `rowdiff.py`): **149 -> 133 regressing rows, 50 -> 45 apps**.
All other gate steps PASS (oracle-correct as before).

| group | before (flip + re-key) | with P1 | apps |
|---|---|---|---|
| K (lost recognizers) | 90 rows, 25 apps | 90 rows, 25 apps (unchanged: no K app contains `*&x`) | bint 3, catalan 4, cint 4, cobint 4, fint 4, ln2 2, tarray 4, tforblk 4, tforsco 4, tgnarly 2, tlmod 2, tlmul 4, tm 3, tm1mu 4, tmodp2 4, tpeepi 4, tphi 3, tpihexb 4, tpromo2 4, tpromo32 4, tptrarr 4, tstr 3, tstring 4, tsvbuf2 4, tvlaparm 4 (tfreopen's 4 rows are gone through the S3p7b re-key) |
| G (typed path) | 59 rows, 25 apps | **43 rows, 20 apps** | see the table below |

The six apps that really contain `*&x` (S3p7b counted seven: **tregdecl has no `&` in its source**, its "addr" class is another address
insn): tfuzzblk, tfuzzcl3, tfuzzcl5, tfuzzcl7, tfuzzclo **recover completely** (-15 rows), tfuzzscp loses its size row (-1 row; cycles
+0.2 % -> +0.01 / +0.08 %; its `(*(*&q5))` is a pointer object whose token flag survives), tenumshd's two cycle rows shrink slightly (+0.34 %
-> +0.32 %, +0.29 % -> +0.27 %).

Remaining G table (43 rows, 20 apps; cause from `S3p7b/q3/q3-summary.txt`):

| cause | apps (rows) | batch |
|---|---|---|
| conversion before store/shift (13 apps, 31 rows) | tblkhide 2, tblkptr 3, tblkpv 1, tblktern 3, tblkword 3, tc99scpe 3, tcmpval 2, tenumshd 2, tfixptr 2, tforhome 1, tgenedge 4, tldhexx 2, tshlcnt 3 | P2 |
| residual `addr` | tfuzzscp 2 (pointer token flag), tregdecl 2 (not `*&x`) | P1b (token scans) / unknown |
| constant placement | tfuzzcl6 2, tpostcmp 2 | P3 |
| typing | terrno 1 | P3 |
| cycles only | tblkcnv 2, tswblk 1 | unknown |

K is unchanged by P1 (no K app contains `*&x`), as expected.

## Q5. Programme sizing (analysis only; no P2/P3 prototype)

What P1 teaches:

* A parent-visible batch of this kind changes parent output only where its shape occurs. `*&x` occurs in 15 of 817 apps and in 6 of
  13 627 corpus files, so the collateral was one kernel in one non-baselined mode and 0 rows. The cost of such a batch is in the kernels
  and generic selectors keyed on exact MIR (`pointer-condition-main`), plus **pre-existing bugs that the old shape hid** (x352, x354 here: 2 REGRESSION
  rows in the oracle although the fold is the identity). Each batch therefore needs the corpus + seed/mutant metamorphic oracle, not just the gate.
* The fold is only as good as the surrounding facts: 34.5 % of the mutants still do not compile to their seed's size because the token
  pre-scans (`dcc_func.c:1357`, `dcc_global_scan.c:127`) keep `x` address-taken. Those scans are the same deferred/over-approximating
  machinery the plan wants to delete; a P1b that makes them AST-derived is architecture work (S3p6c/S3p8), not a perf patch.

| batch | scope | parent exposure | estimate |
|---|---|---|---|
| P1 | `*&x` (done) | 15 apps, 1 kernel | **bounded**: 26 LOC, 1 kernel re-key |
| P2 store/shift-count widening elision | every function-scope narrow->wide store and shift count (13 G apps / 31 rows; S3p7a's `mir_fold_store_widening`: pf1 45 -> 33, 48 -> 36, 57 -> 42 insns, i.e. -25 % on the typed block shape) | all programs; the S3p7a fold on the flip tree fixed tblkword and **newly regressed 7 apps** (adaint +0.0005 %, tbfexpr, tblkdtag, tlogblk +33 cycles, tnestfor, tsjdeep **44 099 -> 136 644 cycles (x3)**, ttdgrid +1 %, `probe/S3p7a/af.txt`, `rf.txt`): generic selectors keyed on the exact `storeind`/widen shape, not whole-function kernels. The fold itself is principled (the value's extension is implied by the store width); the collateral is not sized | **UNKNOWN until probed**: needs the fold re-created on the parent (S3p7a dropped it and it is not in `probe/S3p7a/`; one pass in `dcc_mir.c`) and one gate + RG to see the parent collateral; the only data point is 7 newly regressed apps on the flip tree (no kernel named; the S3p7a work did not attribute them) |
| P3 typed `d++`/`+=` on narrow locals, constant placement | tpihexb `visit_indices` 447 -> 1752 B (generic spilled-scalar-cfg selector emits 4x for `type=34` increments), tpeepi `count_open` 341 -> 617 B, terrno, tpostcmp, tfuzzcl6 | S3p7b's "a-lite" (retype constants in place) changed **22 of 51** apps' parent output and broke function-scope kernels; a selector fix must reproduce the untyped-increment lowering for typed operands, a change in the generic selectors | **UNBOUNDED as framed** (selector work); only the constant-placement/typing rows (3 apps, 5 rows) look bounded |
| K | 25 apps, 27 kernels | none on the parent (re-keys are parent-neutral) | bounded in count, 3-5 kLOC (S3p7b Q5/Q7) |

Programme verdict: **UNKNOWN until P2 is probed, and likely not "bounded and small"**. P1 is bounded but covers 11 % of the rows; the K
re-keys are bounded but large; P2 is the deciding batch (31 of the 43 remaining G rows) and the only evidence on it (S3p7a) is adverse.
Suggested order: (1) land P1 (Q6); (2) probe P2 on the parent with RG + oracle + gate, a measure-first phase like this one: if its parent
collateral is below ~5 apps re-keyed the programme is bounded, if it hits generic selectors broadly, stop and take S3p7b option A/B; (3) only
then K re-keys. The user's alternatives from S3p7b (A: identity-only; B: re-record 43-59 small G rows) are unchanged, but note P1 shrank
the B ask from 59 to 43 rows (+0.0 .. +7.5 %, all `t*` feature tests).

## Q6. Phase 1 plan for P1 as a landable parent batch

* Files: `src/dcc/dcc_ast_build.c` (+25/-1: `ast_deref_address_is_identity`, `ast_deref_address_folds`, the guard in `ast_build_va_builtin`, the fold
  in `p_unary_operand`). No MIR change. Rebase onto `95857076`.
* Dead code in the same commit (deadcode <= 103): `mir_addressed_ident_deferred` (`dcc_mir.c:3423`) and its three branches (`:3446`,
  `:3509`, `:3676`, the `operand_type = 0` case); census above shows 0 hits over 13 574 files x 2 modes, so it is orphaned by the
  existing `symbol == NULL` fold, not by P1, but it is the same feature and belongs in the commit; prove with `deadcode.sh` and a repeat of
  the instrumented RG. The `*&x` repair at `:12537` stays (live until the flip).
* Kernel: either re-key `pointer-condition-main` (alternate profile, ~100-200 generated LOC, byte-identical tptrcnd bare output on the
  parent as the proof) or get the user's explicit OK to lose it in bare mode. Recommended: re-key, in the same batch.
* Tests (8.3, none exist): `tests/tstarand.c` + `tests/baselines/tstarand.txt` (clang ASan/UBSan) covering the reads/writes/`++`/`+=`/
  `sizeof`/volatile/parameter/global/static/for-init/nested-block forms of `neg/` (`nvol1 nprm1 nflt1 nmix1 ndbl1 nshd1 nvac1 nst1 nst2 nun1 nar1 nar2`),
  appended perf row; `scripts/tests/test_s3p7c.py`: (1) `.mac` of each shape written with `*&x` equals the `.mac` of the same program written
  with `x` (fails on the parent, plain/`-g`/`-fno-narrow`; this is the strong shape test the 65 %/11 % numbers justify), (2) diagnostics:
  register `*&r`/`&*&r`, `va_start(ap, *&last)`, `*&5`, enum, undeclared, `*&a = 0` unchanged; plus `tests/diagnostics` entries for register and
  `va_start` if that directory takes them.
* Proof: `prove.py --type fix` (new test + perf row; output is allowed to change) with `--extra probe/S3p7c/mut --extra probe/S3p7c/neg`,
  RG classification as in Q3(a) (expected diffs: only `*&x` programs, the 12 rc 1->0 files), the seed/mutant oracle of Q3(b) (`oraclesplit`
  on `mutd` and `seeds`, `meta.py`), `sansplit.py` as in Q3(d), `gate-auto full` (0 regressing rows; appended rows only), deadcode.
* Risks: unmasking more pre-existing bugs (x352, x354; each now has a repro in `gaps/`; Phase 1's oracle will list them as REGRESSION unless
  the metamorphic table is quoted); bare-mode kernel losses invisible to the gate (RG with `--stats` is the detector); the token flag keeps
  pointer and global objects in memory (a later P1b); `va_start` guard is a negative guard to preserve an error message (drop it only with
  the user's consent: GCC and clang accept `va_start(ap, *&last)`).

## Bugs found, not fixed (captured under `~/dcc-plan/gaps/`, all reproduced on the parent `a143ec68`, clang-valid)

| file | kind | symptom (expected vs actual) |
|---|---|---|
| `S3p7cx350.c` | wrong output | `(*&fp)(7)` on a function pointer: clang `14`; dcc nothing (peep) / `-268` (nopeep) (predecessor) |
| `S3p7cx351.c` | valid C rejected | `static inline` function reading its parameter as `*&a`, called with a constant argument: `dcc: fatal: MIR emission is required` (11 corpus mutants) |
| `S3p7cx352.c` | wrong output | `char *p = *&ac;` (array) then `(*p)++`: clang `old=t new=u`, dcc garbage |
| `S3p7cx353.c` | valid C rejected | `p = *&ac;` (array decays): `E0920 incompatible integer to pointer assignment` |
| `S3p7cx354.c` | wrong output | a global read before a same-named local is declared later in the same function reads the later object: clang `35`, dcc `652585` |
| `S3p7cx355.c` | wrong output/crash | `if (sp2 >= 4) note_overflow(); (*&stack2)[sp2++] = v;` in a `static inline` function: runs away (`unhandled BDOS FUNCTION`) |
| `S3p7cx356.c` | host UB (ASan/UBSan) | a call to a function with 18+ parameters reads `proto_types[16]` in `expected_arg_type` (`dcc_expr.c:1155`) out of bounds |

## Rule slips and tooling gaps

* A single hand-run `runall.py --apps <16 apps> --update-perf-baseline --perf-baseline-file <scratch>` under `flock /tmp/dcc-heavy.lock`
  (the handoff's instruction) to list improved rows: no splitter prints per-row improvements, `gate-auto` only reports regressions
  (**tooling gap**: a `--perf-diff` option on the gate would print improved rows). The checked CSV was not touched.
* `cp` of corpus files into `mutd/` and `seeds/` (copies of existing files), `git diff > *.patch`, program output redirects; a few
  read-only `python3 - <<EOF` tabulations of existing logs (no file written); `rm -f` of my own superseded scratch script. All source and probe
  files were written with the create/edit tools (`cmp1.sh`, `com1.sh`, `negprobe.py`, `occ.py`, `occdd.py`, `dd-all.sh`, `meta.py`,
  `an-stat.py`, `an-lines.py`, `rowdiff.py`, `valid-run.sh`, `pred-fatal.sh`, `varsize.sh`, `classify.sh` and the q2 repros).
* Worktrees I created: `s3p7c-v2` (kept, scratch) and `s3p7c-ins` (removed after the census). The `s3p7c` binary built by incremental
  builds is ~66 KB smaller than a first build of the same source (`13 854 712` vs `13 920 600` B); every splitter result used per-host builds.
  The `w-*` scratch directories under `probe/S3p7c/` were deleted.
* `oraclesplit` classifies by clang output; for generator programs with plain `int` it is dominated by SAME-WRONG: a seed/mutant
  (metamorphic) mode would be the right tool (`meta.py` does it offline from two TSVs).
