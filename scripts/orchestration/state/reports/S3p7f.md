# S3p7f Phase 0 report: removing the G rows with ZERO parent regressions (option C1, design probe, Opus)

Base `9642a17a`. Nothing committed, staged or pushed. Trees (uncommitted, mine): `/home/dave/dcc-wt/s3p7f-par` (main +
`probe/S3p7f/proto7b.patch`), `/home/dave/dcc-wt/s3p7f-flip` (main + `flipview-full.patch` + `proto7b.patch`, the patch applied
to both trees without conflict), `s3p7f-diag`/`s3p7f-diagf` (main / flip + `diag-slotwhy.patch`, env `DCC_S7F_SLOTWHY=<fn>`
prints which slot-skip predicate of `mir_prepare_backend_slots` fires). Artefacts in `~/dcc-plan/probe/S3p7f/`: `proto1..8.patch`
(history), `proto7b.patch` (FINAL measured prototype), `g20.sh` (per-function probe of the 20 G apps), `dom.py`, `fdiff.py`,
`rowcmp.py`, `impr.py`, `q1/` dumps, `gate-*.log`, `rows-flip*.txt`, `rg-par1.log`, `time-par2.log`, `oracle-par1.log`,
`perf-scratch.csv` + `improved-rows.txt`, `handoff.md`.

## Verdict: GO

One mechanism, **costed implicit-conversion fold accepted only under EXACT path dominance**, removes **18 of the 43 flip rows
(43 -> 25, 0 new rows; 20 / 43 -> 23 with the optional nop-compaction role 32, see F)** and is a **parent perf win with 0
regressing rows** (gate full PASS; 100 apps improve, 194 cells
better). Nopeep cycles and bytes cannot regress by construction (below); peep is covered by measurement plus an
instruction-count guard. It subsumes the parked P2 (6 of P2's 7 rows are among the 18, tblkword peep cycles stays at +0.01 %;
12 rows beyond P2). 25 rows remain
(residual list in Q5): they are not conversion costs the selector can recover without a trade-off.

| Gate | Result |
|---|---|
| G1 selector-level cause | MET (Q1): 6 representative functions, decision point named |
| G2 mechanism + zero-regression argument + rejected alternatives | MET (Q2): C (trial-and-pick) with exact dominance; A/B/D/E rejected or deferred with reasons; P2b's model error found |
| G3 measured parent gate + flip rows | MET (Q3): parent `GATE full PASS` (`gate-par4.log`), flip 43 -> 25 (`gate-flip5.log`, `rows-flip5.txt`; 43 -> 23 with role 32, `rows-flip2.txt`/`rows-flip4.txt`), RG/oracle/time |
| G4 verdict + residual list | MET (Q4/Q5) |

## Q1. Mechanism at selector level (G1)

Probes: perf config (`-fstack-check -ffloatio -flongio`), `DCC_MIR_REPORT`, `DCC_MIR_BACKEND_SLOT_REPORT`, `DCC_MIR_COST_REPORT`,
the diag tree's per-value slot-skip predicates, per-function `.mac` diffs (`fdiff.py`).

| function | extra code on the flip | decision point (selector) | cause | class |
|---|---|---|---|---|
| tblkhide `hides_struct_parameter` | 2-byte slot + `ld (ix-3),l/h; ld l,h,(ix-3)` round trip | spilled-scalar-cfg `mir_prepare_backend_slots` (`dcc_mir_spilled_cfg.c` ~15706): v13 (u8 narrowing of n) gets a slot because `mir_backend_slot_forwardable` -> `mir_can_forward_hl_to_next` fails: `mir_forward_skip_target_ex` stops at `const v5=4` since `mir_const_is_transparent_zero_rhs_operand` demands the consuming binary at instruction+1, and the typed lowering put the operand widen `unary v6=(int)v13` between const and binary (parent: fwd=1). The widen/narrow emit no code themselves | positional adjacency: MIR conversion placement x selector adjacency predicate |
| tcmpval `member_mod_block` | 4-byte slot, 8 store/reload insns before `call __lms` | `mir_wide_backend_slot_forwardable`: a wide rhs is forwarded only for commutative ops (`mir_wide_binary_rhs_pair_supported`); `%` with explicit `(long)u16` rhs is not. Parent: narrow rhs, the binary emitter extends it inline (`ld de,0`) after pushing the lhs | selector whitelist gap for an explicit unary producer |
| tblkptr `sub_int` | lhs and rhs stored to slots, reloaded, pushed | the planned stack handoff of the wide binary lhs needs the rhs producer adjacent; the explicit `(long)int` unary sits between | positional adjacency (same family as hsp) |
| tswblk `loop_cases` | IY home + different compare idiom, 207 B vs 237 B but +3.5 % peep cycles | mir-v1 policy (`mir_apply_mir_v1_policy`): with the explicit unaries the static score prefers the IY-home `spilled-phi-slot` variant (3447.5 vs 3365 incl. bytes); the folded alternative reproduces the parent code but is 30 B larger | regime choice by the static model (smaller but slower); not a local gap |
| tgenedge `divide` (`(ulong)q*D + r`) | wide add via slot + `add hl,bc; jp nc; inc de` instead of push/`adc` (6 x) | spilled wide-add emitter picks the "wide + zero-extended word" form for an explicit `(ulong)r` operand; with the fold the alternative is path-dominant (with proto8's call-aware segments) but has more instructions (497 vs 477 lines; parent 447): other typed-path differences remain | selector emitter choice + residual typed MIR (INC/const typing) |
| tforhome `counter_in_block` (INC) | `push hl; pop hl` and `push hl; ld hl,1; ex de,hl; pop hl` instead of `ld de,1` | typed u8 `--` lowers to `binary - type=33 off2=33` with `const 1 type=33`; the byte-binary emitter materialises the constant through HL; the parent's untyped binary uses the 16-bit `ld de,1; sbc hl,de` path. Pass 6 (`mir_fold_normalized_byte_conversions`) aliases the `(int)i` widen but leaves its nop between `const 0` and the compare | selector (byte-binary emitter) + nop placement; not a conversion |

Answer to "selector, MIR or nop/tag?": the dominant G cost is **positional**: the typed lowering's explicit conversion
instructions break adjacency-based forwarding/handoff predicates of the spilled selector (hsp, sub_int, mmb's whitelist).
Removing the conversion from the MIR (implicit form) restores the parent code exactly in those functions; tags (flag 512) did
not matter in any measured function (as S3p7e's g1); nop placement matters only where a nop sits between a const and its
binary. tswblk/tgenedge/tforhome/tenumshd/tpostcmp are not conversion-local (regime choice, INC/byte arithmetic, negative
narrow constants).

## Q2. Candidates and choice (G2)

| | mechanism | zero-regression argument | hand LOC | G rows | parent rows touched |
|---|---|---|---|---|---|
| A | costed fold, static model (P2/P2b) | none: measured adverse (P2b calc/calcopt/tretnar +50 nopeep). **Model error found**: the normalization loop compares the alternative with the incumbent BEFORE `mir_refine_selected_homed_candidate` (and jump threading) run after the loop; my first gate reproduced exactly calc/calcopt nopeep 4 393 303 -> 4 393 353 (+50, P2b's number): `is_digit` alternative 37 lines beat the unrefined 40-line incumbent but the refined incumbent is 31 lines. Second error: static T-states are loop/skip-weighted priors (8^depth, 0.5^skip) | ~150 | ~10 | many, unbounded |
| B | selector parity: generalise each adjacency/whitelist predicate (`mir_const_is_transparent_zero_rhs_operand`, `mir_wide_binary_rhs_pair_supported`, planned stack handoff, ...) | by measurement only, each predicate is parent-visible and they are many (3 different ones in 3 functions) | unbounded | per predicate | all function-scope code |
| **C (chosen)** | trial-and-pick in the existing normalization loop (`mir_end_function`, pass 11): fold the conversions the emitters already handle implicitly (A's roles), regenerate, refine both streams, compare jump-threaded copies by **exact dominance**, keep the incumbent otherwise | **nopeep cycles and bytes by construction**: both streams implement the same MIR CFG; segments are cut at MIR block labels (asm `L(base+k)`, allocated first by every generic emitter) and shared emitter labels; inside a segment branches are local and forward, so the T-states from entry to each successor are bounded [min, max]; accept only if every candidate max <= incumbent min per successor (calls must match one to one and lie on all paths), or the control skeleton is identical and every basic block is <=; bytes <=; never against/for `scheduled-machine-cfg` or exact-kernel streams. Peep: by measurement + guard "no more instructions" (tnddecay `byte_plane` was faster nopeep, +22 cycles after dccpeep) | ~550 prototype (fold ~150, comparators ~400); clean ~400 | 18 measured (20 with F) | 100 apps improve, 0 worse |
| D | typed-increment parity (retype byte INC/DEC to the 16-bit form) | none yet; needs a demanded-bits proof for the loop variable (tenumshd for_uchar decided before selection) | ~80 | tforhome, tenumshd, tpostcmp (5 rows) | every u8 loop |
| E | dead epilogue after trailing `nop`; init-const tag | bytes only; no measured G function needs it | ~30 | 0 measured | few |
| F | anonymous-nop compaction between a const and its binary (role 32) | measured: +2 flip rows (tblkpv nopeep, terrno nopeep), parent gate PASS with it (`gate-par2.log`); but it changed `S3p7c/mut/a001411.c` nopeep output (a file whose output already differs between peep and nopeep on the parent: unproven either way) and its reference scan made `-gline` compile time 27x (tstring). Off by default in proto7b; optional add-on after a soundness check and an O(n) reference map | ~40 | 2 | as C |

Fold roles (all require: single-use conversion `unary op 0`, integer non-bool non-pointer, no object tag, no bit-field,
non-constant source, no volatile consumer): (1) indirect-store value, widening 1/2 -> 2/4 and store <= widened (P2);
(2) shift count, any integer -> <= 2 bytes (P2); (4) non-shift binary operand, conversion width == computation width,
not 16-bit `/` `%`; (8) return value 1/2 -> 2 bytes. Byte sources of roles 4/8 must be `mir_value_is_normalized_byte`
(the first gate caught tenumshd `for_uchar` 763 -> 1275: a typed u8 `n++` keeps high-byte debris). The folded unary is
REMOVED (not nop'd: a nop between const and binary keeps hsp broken), fixing `word_divmod_partner` indices.

## Q3. Measurements (G3)

**Parent** (`s3p7f-par`, flip off):
* gate: proto5 FAIL (tenumshd wrong output + 9 rows: the refine error), proto7 `GATE full PASS` (`gate-par2.log`),
  proto8 PASS, **proto7b (final) `GATE full PASS`** (`gate-par4.log`): unit PASS, 0 regressing rows stack + nostack.
* improved rows (scratch `runall.py --apps <104 changed apps> --update-perf-baseline --perf-baseline-file perf-scratch.csv`
  under the heavy lock, proto7; `improved-rows.txt`): **100 apps, 194 cells better**, e.g. a1 nopeep -1.16 %, attnc11 peep
  -0.25 % and -128/-256 B, calc/calcopt -128 B, plus tblk*/tshlcnt; 2 cells worse = tc89c2 (reads `clock()`/`time()` via
  BDOS: run-to-run noise; its 2 changed functions are block-dominated; the gate passed it).
* RG (`rg-par1.log`, proto7 vs `s3p7e-base`, tests + S3p1/cr..cr4, S3p3a/cr, S3p6a/cr, S3p7c/mut, S3p7c/neg, S3p7d/gen,
  13 690 files x plain/g/gline/stk/nonarrow/c): **only `.mac` differs** (17 937 DIFF lines), rc/stdout/stderr identical,
  `-g` identical; plain 3 587 files changed, **larger 0**, net -32 313 lines (-0.17 %), largest -510.
* oracle (`oracle-par1.log`, proto7, S3p7d/gen2 + S3p7c/mut, default/nonarrow/nopeep): REGRESSION 0, OK 4383, SAME-WRONG 1744,
  DIFF-WRONG 2 (nopeep): a001273 = remote 20 s timeout (local output identical to the parent), a001411 = role 32 only
  (proto7b output equals the parent; the parent's own peep and nopeep outputs differ on it: pre-existing, unreduced).
* compile time (`time-par2.log`, proto7b, `--tests`, bee): **TIME PASS**, median 1.055, p90 1.347, max 2.12 (tm1mu `-gline`),
  total **1.132** (proto7 with role 32: FAIL, 27x tstring `-gline`). Cost: one more candidate generation + two refines per
  function with a fold site, plus the incumbent refine in every function (avoidable, see plan).

**Flip tree** (`s3p7f-flip` = flip + view + proto7b, `gate-flip5.log`, `rows-flip5.txt` vs `probe/S3p7e/rows-flipview2.txt`):
**43 -> 25 rows, 18 removed, 0 NEW.** Removed: tblkhide 2, tblkptr 2 (nopeep cycles, peep bytes), tblktern 3,
tblkword 2 (nopeep, peep bytes), tcmpval 2, tfuzzscp 1 (nopeep), tldhexx 2, tregdecl 1 (peep), tshlcnt 3. With role 32
(proto7, `gate-flip2.log`; also `gate-flip4.log`, where the flip tree still carried role 32): 43 -> 23, plus tblkpv 1 and
terrno 1.

## Q4. Exclusion round

One gate round of fixes (proto5 -> proto7): byte-normalisation guard (correctness), refine-aware/jump-threaded comparison
(the P2b model error), instruction-count guard (peep). Second parent gate PASS. Role 32 then switched off by default
(oracle doubt, compile time); proto7b re-gated: parent PASS (`gate-par4.log`), flip 25 rows (`gate-flip5.log`).

## Q5. Residual rows, plan and verdict (G4)

| residual (25 rows) | % / bytes | why not removed |
|---|---|---|
| tgenedge 4 (nopeep +4.95 %, peep +5.75 %, +128 B both) | worst | proto7b: `divide` alternative rejected (rigid segment: helper calls + branches); proto8's call-aware segments make it path-dominant but it has more instructions (497 lines vs 477; parent 447): typed INC/const differences remain |
| tswblk peep +3.51 % | | regime choice (smaller, slower); folded alternative 30 B larger: not dominant |
| tfixptr 2 (+1.60/+2.13 %) | | alternative slower in one block, faster elsewhere: trade-off |
| tc99scpe 3 (+0.65/+0.72 %, +128 B nopeep) | | alternative slower in one segment (79 vs 62 T) |
| tblkcnv 2 (+0.86/+0.74 %) | | alternative slower (2192 vs 2040 T) |
| tblkpv nopeep +0.72 %, terrno nopeep +0.01 % | | removed by role 32 (nop between a const and its binary, left by pass 6's alias fold) |
| tforhome nopeep +0.90 %, tenumshd 2 (+0.30/+0.27 %), tpostcmp 2 (+0.12/+0.25 %) | | typed byte INC/DEC and a negative narrow constant (D, not conversions) |
| tfuzzcl6 2 (+0.13/+0.04 %) | | alternative slower in one block (639 vs 553 T) |
| tblkptr peep +0.02 %, tblkword peep +0.01 %, tfuzzscp peep +0.03 %, tregdecl nopeep +0.02 % | tiny | return_char_inc/dec, block_expr (bytes), peep-only drift |

The user still has to accept (re-record) these 25 rows (23 with role 32) when the flip lands, or fund D (INC parity) for 5 of them.

**Batches (parent first, each independent of the flip):**

| batch | scope / files | LOC | rows (flip) | parent risk | model |
|---|---|---|---|---|---|
| F1 exact-dominance acceptance | `dcc_mir_select.c`: segment + block comparators (drop `DCC_S7F_*` knobs/reports, keep one `DCC_MIR_COST_REPORT` line), pass 11 wiring with refine of both streams; refine the incumbent only when the fold changed something (compile time) | ~350 | 0 alone | none (no pass uses it yet) | Sonnet |
| F2 implicit-conversion fold | `dcc_mir.c` `mir_fold_implicit_conversions` (roles 1/2/4/8, normalized-byte guard, removal helper with `word_divmod_partner`/debug/declaration fix-up), `dcc_mir_internal.h`; replaces parked P2 (do not land P2) | ~170 | 18 (6 of them P2's); +2 with role 32 | measured 0 rows; 3 587 corpus files smaller | Sonnet |
| proof | `prove.py --type fix` + `rgsplit --stats` (expected .mac-only, larger 0), `oraclesplit` gen2+mut+`--tests`, `sansplit`, `timesplit --tests` (<= 1.15), fuzz BLK1/BLK2/FLT | - | - | - | - |
| then KV1/KV2 (S3p7e plan) with the 25 residual rows decided by the user | | | | | |

No clean landable patch was produced: `proto7b.patch` (applies to main and to main + flipview-full) is the measured
prototype; F1/F2 must drop the `DCC_S7F_*` knobs and reports, the dormant role-32 code and the `mir_s7f_` prefixes, and add
the incumbent-refine-only-when-folded change. The failing flip gates left `~/dcc-sync-orch-gate-S3p7f-flip` on bee
(`hosts-status.py --clean`, orchestrator).

Tests (existing files, behaviour only): a function-scope twin of `hides_struct_parameter` and of `member_mod_block` in
`tests/tblkhide.c`/`tests/tcmpval.c` style would only restate perf; better a `scripts/tests` case asserting that the
`hides_struct_parameter`-shaped function-scope twin has no backend slot (`ld (ix-3)` absent) and that a u8 loop counter
promoted after `n++` (tenumshd `for_uchar` shape) prints 763 (the guard that the first gate caught). Dead code orphaned: none.

## Bugs found, not fixed

none reduced. Observation (pre-existing, unreduced): `~/dcc-plan/probe/S3p7c/mut/a001411.c` gives different output on the
PARENT with peep (F2=113) and nopeep (F2=111) (clang: 115; part of it is 16-bit `size_t`).

## Rule slips and tooling gaps

* One empty `cat > /dev/null <<'EOF'` heredoc (no file written); one `cp` of a corpus `.c` into `probe/S3p7f/ox/`
  (`a1273.c`, a probe copy); one `handoff.md.new` created by mistake and removed.
* `proto7b.patch` was first written before the role-32 default edit landed, so `gate-flip4.log` measured the flip tree WITH
  role 32 (23 rows); corrected and re-gated (`gate-flip5.log`, 25 rows). The parent gate `gate-par4.log` is role 32 off.
* Per-function probes (`g20.sh`, single compiles) ran locally; corpus work went through rgsplit/oraclesplit/timesplit/gate-auto.
* Gap: no splitter prints improved perf rows (scratch runall used, as S3p7d).
