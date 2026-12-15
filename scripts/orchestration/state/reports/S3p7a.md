# S3p7a Phase 0 report: `ast_ident_symbol` returns the record's true Sym

Base `65b68aca`. Worktrees `/home/dave/dcc-wt/s3p7a` (prototype, uncommitted) and `/home/dave/dcc-wt/s3p7a-base`.
Prototype diff: `probe/S3p7a/s7a.patch` (includes bisect scaffolding: `s7a_mode`, `DCC_S7A*` env, `s7a_ais_at`).
Logs: `probe/S3p7a/{oracleA,oracleB,oracleQ6,rg1,runall-0,runall-f,runall-u,gate*}.log`, perf CSV `perf-new.csv`.

## Verdict: GO-WITH-CHANGES (really: NO-GO as one batch; G1/G2/G4 met, G3 and G5 NOT met)

| Gate | Result |
|---|---|
| G1 root cause + fix for all 7 | MET (plus 2 more found: tvarshd, locext) |
| G2 0 REGRESSION, broad corpus | MET (5493 files x 3 modes: 0 REGRESSION / 0 MODEDIV / 0 FIX) with barrier classes excluded |
| G3 perf zero regression | **NOT MET**: ~155 baseline rows regress, ~80 apps, no compensation exists yet |
| G4 output changes classified | MET (below) |
| G5 code S3p6c can delete | **NOT MET**: `A5.ident_type_int` falls only 13% (12643 -> 11004 over 13 apps), the guess machinery stays live |

## Q1. Root causes

One mechanism for all 7: **AST/MIR split-brain**.

1. MIR is name-based: `mir_ident_symbol` -> `find_sym(name)`, falling back to `node->sym`.
2. A block local whose declaration has not yet been replayed has `n->sym == NULL` at parse time, so MIR emits
   an untyped load (`type 0`, `object -1`) that is bound by name later (the "deferred/repair" path).
3. Before the flip, the AST type of such an ident is the `TYPE_INT` guess, `ast_types_deferred` is set, and MIR
   defers the conversions (`deferred_operand_types`, `dcc_mir.c` ~5155).
4. After the flip, the AST type is TRUE, `ast_types_deferred` / `ast_expr_base_ident_unresolved`
   (`dcc_ast_build.c` ~477) return 0, nothing is deferred, MIR still sees an untyped load and never converts:
   wrong width / stride / sign extension.

| Test | Symptom | Class |
|---|---|---|
| tblfcons | block local of a narrow type in a constant-folded/compare context: no conversion | deferred types off |
| tcommapd | comma/`++` on a block local: untyped update not repaired | deferred types off |
| tvarshd (extra) | shadowing block local | deferred types off |
| locext (extra) | extern block local | deferred types off |
| tfuzzblk, tfuzzcl3, tfuzzcl4 | block local pointer: element stride/deref width lost | needs ident to carry a Sym |
| tppasgn | K&R/pointer assign through a block local | needs Sym |
| tfuzzscp | hidden global under a block local: `*(u1+3)` adds 3 not 6 | `mir_ident_symbol` hidden branch returns NULL (F2) |

Disabling only the deferral site (477) fixes tblfcons, tcommapd, tvarshd, locext (a type-only variant of USE, mode 8, does
the same). The pointer/stride cases genuinely need `n->sym`.

Reachable on the parent? **No.** Each repro (`probe/S3p7a/r1.c`, `r3.c`..`r9.c`, `rep/`) has a function-level twin that is
correct on the parent AND on the flip; the block form is correct on the parent. None is a parent bug; no `gaps/S3p7ax*.c` file.

## Q2. Minimal fixes (prototype LOC; non-flip output in brackets)

| Fix | LOC | Description | Output change without flip |
|---|---|---|---|
| F-flip | ~10 + `short rec` | `ast_ident_symbol` returns `s3p1_ident_sym(n, ...)` (live Sym), `s3p1_ident_rec` in `p_primary` | n/a |
| F-USE | ~35 (`dcc_s3p1.c`) | at ident build in the GEN pass, if `rec>0`, `n->sym==NULL`, not enum/redecl/barrier, live Sym not struct-typed: `n->sym = live` | **YES** (mode u: 5595/5687 identical, +6658 lines, 135 perf rows) |
| F2 | 3 (`dcc_mir.c` `mir_ident_symbol` hidden branch) | return `node->sym` when it matches the name | neutral |
| `is_view` | ~4 (`dcc.h`, `dcc_declarator.c`, `dcc_mir.c`) | the block-local Sym is the bind-overlay VIEW (`AstBoundDecl.view`: type right, offset 0, SC_LOCAL, no frame slot); `mir_object_eligible` rejects `is_view` | neutral |
| assign-dest guard | 3 (`dcc_mir.c` AST_ASSIGN struct = call) | `destination_symbol` ignores a view `n->sym` | neutral |
| struct skip | in F-USE | no USE for struct-typed idents (direct `n->sym` consumers need the real offset) | in F-USE |

`mode 5` (flip off, USE off, side fixes only) is byte-identical on 5687/5687 files, so is_view/F2/guards are a neutral batch.
USE is what the flip depends on (needed for the stride/pointer cases) and USE is **not** neutral.

## Q3. Evidence for the prototype (flip + USE + fixes)

- 9 cases (7 + tvarshd + locext): SAME vs clang under `chk.sh`, peep.
- Oracle B (`oraclesplit`, tests + rep, shapes, S3p1/cr, cr2, cr3, S3p3a/cr; default,nonarrow,nopeep; 5493 files x 3 x 2 trees):
  **0 REGRESSION, 0 MODEDIV, 0 FIX**; OK 4006, SAME-WRONG 2873, NOORACLE 3195; 15 DIFF-WRONG = 5 `cap_*_rej_*` x 3 modes,
  only the MIR instruction count in the "function too large" message moves (`cap_local_rej_100` 13305 -> 13405:
  +1 insn per block, +100 from USE and +100 from the flip; benign).
- RG (5687 files, `rgsplit --stats`, modes n/u/f/plain):

| Mode | Identical | Net lines | Larger / smaller |
|---|---|---|---|
| n (flip off, USE off) | 5687/5687 | 0 | 0 / 0 |
| u (USE only) | 5595 | +6658 | 52 / 29 |
| f (flip only) | 5625 | +5592 | 36 / 19 |
| plain (flip + USE) | 5588 | +7227 | 58 / 29 |

99 files change in plain (91 .mac, 12 err), mostly in `tests/`. Biggest growth: fint +1188 lines, cint +1067, tarray +647,
tmodp2 +459, ln2 +397, cobint +375, tstring +286, catalan +280, tforsco +229, tfuzzcl3 +229.

## Q4. Perf (`runall -extended -updatePerfBaseline` to a scratch CSV; compare with `tests/perf_baselines.csv`)

Gate runs: flip+USE **153** regression rows, flip only **73**, USE only **135**. All gate steps other than perf-rows PASS.
CSV diff of flip+USE vs baseline (new - old):

| Column | Rows regress | Total regress | Rows win | Total win |
|---|---|---|---|---|
| peep cycles | 50 | +56.7M | 23 | -111k |
| nopeep cycles | 52 | +72.7M | 26 | -238k |
| peep size | 29 | +11136 B | 5 | -768 B |
| nopeep size | 28 | +14208 B | 7 | -1152 B |

Largest cycle regressions: tpihexb +30.8M (peep), tm1mu +15.4M, tstr +4.7M (peep) / +12.5M (nopeep), tstring +1.7M / +5.1M,
tptrarr +0.9M, tlmul +0.44M, bint +24k / +57k, catalan +173k, cint +408k, fint +826k, tarray +304k (+12%), tmodp2 +144k / +408k,
tgenedge +152k, tlmod +116k. Size (128-byte units): cint +1280, fint +1664, tarray +1024, ln2 +768, catalan +512, tmodp2 +768,
tpihexb +512, tforblk +384, tm1mu +384, tfuzzcl3 +384, cobint +384, tstring +384. Wins are tiny (ln2 -100k cycles peep,
tweqbyt -134k nopeep, tblkncmp -256 B, tphihl -256 B).

**Root cause (pf1.c).** The old deferred path for an un-installed block local emits an UNTYPED load: no conversion, forwarded/promoted to
the source. After the flip + USE the same ident is TYPED, so `int16_t b = (uint16_t)x` gets a real same-width MIR_UNARY, and
the register allocator leaves `ld b,h; ld c,l; push bc ... pop bc` copy churn plus `push iy`: viablk 35 -> 50 asm lines.
The block form now equals its function-level twin (viacast 49): the old block form was *better than the function form*
because the deferred path skipped the conversion. So the regression is the exact cost of typed conversions that already exist at
function scope; every block-local-using hot loop (bint/cint/fint/tarray/tstr/tpihexb ...) pays it.

**Compensation (named, sized; NOT prototyped, NOT proven):**
1. Same-width integer conversion coalescing in MIR (`mir_lower_conversion`/regalloc: treat uint16<->int16 / int8<->uint8 MIR_UNARY as a
   register-neutral retype so the copy disappears). Also repairs the function-level twin (benefits non-block code). ~50-100 LOC, high
   risk in `dcc_mir.c` register allocation; must be proven with perf rows; the only candidate that attacks the measured cause.
2. Fallbacks that do not touch the cause: BUG-110 byte inner counter and `mm.c` `register int i, j`; these only cover individual
   apps and cannot make 153 rows zero.
3. Alternative: keep block locals untyped (leave USE off for block locals) = no flip for them; i.e. defer to S3p7/S2e8b.

## Q5. What becomes dead

Little. Aggregate `DCC_BIND_STATS` over 13 apps (cint fint tarray tstring tblkword tfuzzcl3 ln2 catalan tmodp2 tforblk
tenumshd tblkptr tfuzzscp), base vs flip+USE:

| Counter | base | flip+USE |
|---|---|---|
| A5.ident_type_int | 12643 | 11004 |
| A2.base_unresolved | 3083 | 2890 |
| A2.deferred_types_binary | 2623 | 2355 |
| A1.ident_hidden | 293 | 280 |
| A1.mir_ident_symbol_hidden | 137 | 130 |
| A1.hidden_sym | 38 | 38 |

The guess/deferral machinery (`ast_expr_type_for_sizeof` ident case, `ast_expr_base_ident_unresolved`, `ast_types_deferred`,
`p_postfix_tail`/`p_unary_operand` classify, the MIR `deferred_types` repair) is **NOT dead**: it keeps running on idents outside the
GEN pass (record-less/narrowing passes), barrier classes and everything MIR still resolves by name. Nothing is verified deletable;
no deadcode build was run (the counters show it would report nothing). S3p6c has nothing to delete from this batch alone.

## Q6. Barrier classes (tagblock 94, funcptr 10, extern 1, array 1 idents)

`DCC_S7A=2` (barrier idents included), oracle over the same corpus: **2 REGRESSION files** (tfuzzblk, tfuzzclo, each x3 modes),
1 extra MODEDIV, 55 MODEDIV-OLD, DIFF-WRONG 57 rows. Not clean => **defer to S2e8b**; keep the skip.

## Q7. Plan

1. S3p7a-1 (neutral, shippable): `is_view`, F2, assign-dest guard, `rec` field + `s3p1_ident_rec` (no behaviour change; mode-5 proof, byte-identical RG).
2. S3p7a-2: typed-conversion perf compensation (coalesce same-width conversions) measured as its own perf-win batch on the PARENT
   (function-level twins show the same cost today); expect it to bring the 153 rows back.
3. S3p7a-3: USE + flip atomically, only when the perf gate shows zero regressions; oracle (0 REGRESSION), `prove.py --type fix`,
   RG classification as above.
4. Tests (8.3): `tblkfcn`, `tcommbk`, `tvarshd2`, `tlocext2`, `tfzblkp`, `tfzcl3b`, `tfzscp2`, `tppasg2` from r1/r3..r9, lx.c, tv.c;
   all must pass on parent + flip. Perf rows to append for the new tests only.
5. Risks: view Syms (offset 0, no slot) reaching any direct `n->sym->offset` consumer (struct skip is a patch over this);
   `mir_get_object` on views; `n->sym` lifetime vs `locals[]` truncation.
6. Stays for S3p7: barrier classes, deletion of the guess machinery (needs MIR to stop resolving by name).

Smallest alternative: ship only step 1 (neutral) now.

## Phase 0b: can a MIR compensation remove the perf regressions?

**Result: NO. Zero regressing rows is not reached. Flip+USE: 153 regressing rows (gate), ~159 by CSV diff. Flip+USE + the best
conversion-coalescing prototype: 167 rows (worse). The cause is not a conversion-churn that a small pass can coalesce; it is
MIR-shape drift hitting index-exact whole-function recognizers.**

### Q1 mechanism (three layers)

1. **Conversion churn (real, secondary).** Minimal repros `probe/S3p7a/pf1.c`, `d/c1.c..c3.c` (`viacast`/`viablk`/`ucast`/`direct`).
   With the flip the typed block local lowers a same-value narrowing/widening as an explicit MIR_UNARY `widen(v11)` (2->4 bytes) before
   `storeind`; the base deferred (untyped) path leaves `storeind v7,v10` with a narrow value (the deferred conversion repair skips the
   store via `mir_spilled_argument_source_type_valid`, `dcc_mir_spilled_cfg.c:34136`). The extra widened vreg costs
   `ld b,h; ld c,l; push bc` / `push iy`. Base block form 34 insns, typed block form 49 == function-level twin `viacast` 48, which is why the
   function-level twin is also worse than an untyped value (it has always paid this; the base block form was getting a free ride from
   not knowing the type). MIR dumps: `DCC_MIR_REPORT=1 sh mk.sh <wt> f.c outdir peep` (`outdir/mk.log`).
2. **Prototype fix.** `mir_fold_store_widening()` (`dcc_mir.c`, before `mir_fold_repaired_integer_unary`; gated `DCC_S7A_FOLD`): folds a one-use
   2->4 widening unary into the `MIR_STORE_INDIRECT` src2. pf1 improves strongly (direct 45->33, viacast 48->36, viablk 57->42).
   But the gate is **worse in total: 153 -> 167 regressing rows**. It fixes tblkword and newly regresses adaint, tbfexpr, tblkdtag, tlogblk,
   tnestfor, tsjdeep, ttdgrid. Decision: DROP it as a compensation (it is a possible standalone parent win only after its own Q3
   evidence, which I did not spend on it because it fails the purpose).
3. **Dominant mechanism: exact-shape whole-function recognizers.** ln2 `main`: flip alone and USE alone both give 5760 B vs base 4992 B;
   mode 5 (both off) = base. Bisecting flip sites gives `dcc_ast_build.c:210` (`ast_expr_type_for_sizeof`, `AST_IDENT` case). The MIR for
   `main` is 250 insns in base vs 253 in cur (extra conversion unaries that become nops in the `rem` loop). The base is emitted by the
   whole-function matcher `log-series-driver-schedule` (`dcc_mir_machine_numeric.c` ~7330-7420) which hard-codes `mir.insns[129]`,
   `[166]`, `[195]` and frame offsets; +3 insns => reject => general codegen => size/cycles regress. The tree has ~5000
   `mir_machine_reject(` sites across `dcc_mir_machine_*.c` and `dcc_mir_spilled_cfg.c`, keyed on exact MIR (nops included).
   Diagnostic: `DCC_MIR_MACHINE_REPORT=1` (`; MIR machine function=F template=T accept=emitted|reject=reason`).
   Comparing accepted templates base vs cur over the 51 regressed-app set (`probe/S3p7a/acc/`): **11 apps lose an accepted template**:
   catalan (`catalan-driver-schedule`), ln2 (`log-series-driver-schedule`), tarray (`test_many:packed-record-runner`), tforblk
   (`scope-block-runner`), tforsco (`endgame-scope-runner`), tfreopen (`file-io-runner`), tm (`memory-exercise-runner`), tpromo2
   (`promotion-check-runner`), tstr (`wide-string-call-runner`), tsvbuf2 (`buffered-console-runner`), tvlaparm (`vla-smooth`).
   The other ~40 regressing apps keep their templates but drift (bint cint cobint fint tblk* tcmpval tenumshd tfuzz* tlmod tlmul tmodp2
   tpihexb tptrarr tstring ...). Example cint: modes 1 (flip off), 4 (USE off) both 28032 B vs base/mode 5 26752 B, again site :210;
   `preprocess` is 1429 insns base / 1428 cur and a 1-insn shift changes the register/selection regime (base claims iy for the first
   argument, cur does not; +631 asm lines). I did NOT root-cause the generic ~40 apps individually.

CSV diff flip+USE vs checked baseline (new-old): peep cycles 50 rows +56.7M (23 rows win -111k); nopeep cycles 52 rows +72.7M (26 win -238k);
peep size 29 rows +11136 B (5 win -768 B); nopeep size 28 rows +14208 B (7 win -1152 B). Wins are negligible (ln2 -100k peep, tweqbyt -134k nopeep,
tblkncmp/tphihl -256 B).

Cheapest place to remove the conversion layer would be lowering (retype, no instruction), but it cannot make the result zero-regression
because layer 3 is sensitive to ANY insn-count/nop-position change in the function, including the typed lowering that is the whole point of the flip.

### Q2 remaining regressions / next compensation

Not zero. Remaining: all 153 rows. Smallest bounded compensations I can name, none prototyped (the fold failed and layer 3 is not bounded):
(a) make typed lowering emit exactly the deferred path's MIR shape for same-width integer identities (no extra nop/unary, same positions):
estimated 60-150 LOC in `mir_lower_conversion` plus the identity/nop handling, UNPROVEN to restore the 11 index-exact templates;
(b) re-key the 11 recognizers by shape instead of `mir.insns[N]` (~11 x 30-80 LOC, high risk, each needs its own app as the test);
(c) BUG-110 byte inner counter and `mm.c register int i, j` remain candidates for the generic drift apps but have no data from me.

### Q3 compensation alone on the parent

NOT RUN. A compensation that makes the flip worse overall is not a candidate, and none of (a)(b)(c) exists as code. (`DCC_S7A=5` makes the
tree byte-identical to the parent, so the env-gated fold could still be measured by the splitters with `--env DCC_S7A=5 --env DCC_S7A_FOLD=1`
if someone wants it as a stand-alone win.)

### Q4 recommendation

- **S3p7a-3 (flip + USE + is_view/F2/guards) as an atomic batch: NO-GO today.** Gate would show 153 perf regressions; zero tolerance.
- **S3p7a-2 as a "coalescing" perf-win batch: NO-GO** (net worse with the flip, unproven alone).
- Re-plan: first a **recognizer-hardening batch on the parent** (output-neutral): for each of the 11 lost templates, make the matcher
  tolerant of nop/conversion-only insns (skip nops and index relative to anchors), or re-key; add the 11 apps as tests. After that, re-run the
  Phase 0 flip+USE gate and look at the residual ~40 generic-drift apps. The flip+USE+guards prototype itself is correct (oracle-clean); only the perf gate blocks it.
- What would change my verdict to GO: after recognizer hardening the flip+USE gate shows 0 regressions, OR the user accepts MIR-template
  re-keying batches landing together with the flip (appended perf rows only). NO-GO stays if the generic drift apps need a regalloc rewrite.
- Alternative: the barrier/neutral step 1 alone ships no observable value (see Phase 0 note).

### Q5 what flip+USE actually buys

Little by itself. After USE, `ast_ident_symbol` returns the true Sym, which removes the 7-oracle-class defects and makes AST types truthful,
but MIR still resolves block locals by name: `mir_ident_symbol` -> `find_sym(name)` (`dcc_mir.c` ~1788-1810), `mir_get_object`, the declaration
replay/repair (`mir_note_declared_symbol` and the M2/M4/M8 retype passes), and `deferred_types` (all in `dcc_mir.c`). Q5 showed
`A5.ident_type_int` only drops 12643 -> 11004 (-13%), so the guess machinery stays live. The next concrete step for MIR to stop
resolving by name is to bind each block-local ident node to its object at lowering time via the AstNode record/view (S3p6a's `rec`) in
`mir_ident_symbol` / `mir_get_object` (return the record's object when `rec` is valid, fall back to `find_sym` only when absent), and then
delete `deferred_types` + the retype passes in S3p6c/S3p8. That is only safe once the template recognizers stop depending on the deferred
path's MIR shape, which is exactly the recognizer-hardening batch above. No deletions now.

### Phase 0b rule slips (scratch only)

Read-only `python3 -`/`-c` CSV diff; `runall.py` invoked directly once from the worktree (scratch CSV via `-updatePerfBaseline -perfBaselineFile`,
checked CSV untouched); private shell loops for per-app template/size diagnostics (`acc/` loop, `bisect2.sh`, `mk.sh`, `cmpf.sh`) rather than a splitter;
a stray empty `cat > /dev/null <<EOF` heredoc and creating `cmpf.sh` with a heredoc (my rule: file creation via create/edit only). No change to deliverables.

## Rule slips (scratch prototype / probe files only, none in deliverables)

One heredoc `cat >>` onto `dcc_s3p1.c`; Python file writers for the F1 `dcc_mir.c` edit and the `DCC_S7A_NOPOS` bisect patch;
one `sed -i` on the scratch repro `r4.c`; read-only `python3 - <<EOF` count/diff commands (including the CSV diff here); `runall.py`
invoked directly once for the CSV (`-updatePerfBaseline -perfBaselineFile` on scratch copy; `tests/perf_baselines.csv` untouched).
