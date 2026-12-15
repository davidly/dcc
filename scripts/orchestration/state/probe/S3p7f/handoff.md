# S3p7f handoff (Phase 0 probe, Opus, option C1: remove the G rows by codegen)

Status: STARTED 2026-12-11 19:40. Read brief, worker-template, README.tools, S3p7e (Q3/Q5/verdict), S3p7d, S3p7b Q3/Q4.

## Trees
* `/home/dave/dcc-wt/s3p7f-par` = main 9642a17a + PROTOTYPE (uncommitted): fold pass `mir_s7f_fold_implicit_conversions`
  (`dcc_mir.c` after `mir_fold_normalized_byte_conversions`), pass 11 + `mir_s7f_blockwise_dominates` (`dcc_mir_select.c`).
  Env knobs: DCC_S7F_KINDS (1 store,2 shift,4 binary operand,8 return; default 15), DCC_S7F_NOP=1 (keep nops),
  DCC_S7F_ACCEPT=static (old static rule), DCC_S7F_REPORT=1, DCC_S7F_FN=name.
* `/home/dave/dcc-wt/s3p7f-flip` = main + flipview-full.patch (43 G rows, `probe/S3p7e/rows-flipview2.txt`); prototype to be applied
* `/home/dave/dcc-wt/s3p7f-diag` (main + `diag-slotwhy.patch`, env DCC_S7F_SLOTWHY=<fn>: which slot-skip predicate fires),
  `/home/dave/dcc-wt/s3p7f-diagf` (= flip + same diag). Both built. Scratch, mine.
* `/home/dave/dcc-wt/s3p7e-base` = main, read-only reference

## Q1 findings so far (selector level)
* hsp (tblkhide): flip spills v13 (u8 narrowing, uses: dead store + widen unary) to a backend slot: `mir_prepare_backend_slots`
  (`dcc_mir_spilled_cfg.c` ~15706) skip-list -> `mir_backend_slot_forwardable` -> `mir_can_forward_hl_to_next` fails because
  `mir_forward_skip_target_ex` stops at `const v5=4`: `mir_const_is_transparent_zero_rhs_operand` requires the binary at
  instruction+1, but the typed lowering put the operand's widen `unary v6=v13` between const and binary. POSITIONAL adjacency.
  Parent: v10 fwd=1. Widen/narrow themselves emit no code (flip = parent + st/reload pair + 2 frame bytes).
* mmb (tcmpval): wide `unary v10=(long)v1` rhs of `%` gets a 4-byte slot (store+reload 8 insns): `mir_wide_backend_slot_forwardable`
  accepts only commutative rhs pair (`mir_wide_binary_rhs_pair_supported`); parent has the narrow rhs inline.
* loop_cases (tswblk): regime change (IY home), flip code 207 B vs parent 237 B but slower: neither dominates.
* `dom.py` (par vs flip per function, perf config, `q1/*.mac`): parent code is a subsequence of flip code (DOM) only in
  hsp, mmb, terrno main, tfuzzcl6 compare_wide_member/compare_shared_member_name, tshlcnt (P2); most others NODOM but same skeleton.

## Plan
Prototype = costed fold (P2 generalised: store, shift, binary operand, return) with PHYSICAL removal of the folded unary
(restores adjacency) and acceptance by EXACT weight-free block dominance (same control skeleton, every straight-line run
<= T-states, bytes <=): zero-regression by construction for nopeep cycles and bytes. Measure flip rows + parent gate.

## Milestones
* 20:20 prototype written in s3p7f-par, building.
* 21:20 proto5 (`probe/S3p7f/proto5.patch`, applies to par and flip): fold roles store/shift(narrowing ok)/binary/return,
  physical removal (+ word_divmod_partner fixup), acceptance = segment dominance (MIR-label segments, per exit
  cand max <= inc min; loops/computed/ldir segments compared block-wise) OR block dominance (identical skeleton,
  per basic block <=); never with scheduled-machine-cfg or exact-kernel streams. g20.sh results `g20-5.txt`:
  restored on flip: tblkhide hsp, tcmpval mmb, tblkptr sub_int, tblkword (all), tenumshd for_uchar (better than parent),
  tshlcnt partly. Gates running: `gate-par1.log`, `gate-flip1.log`.
* 21:45 gate proto5: PARENT FAIL: tenumshd wrong output (for_uchar 763 -> 1275: implicit promotion of a typed u8 `n++`
  result whose high byte has debris; fix = require `mir_value_is_normalized_byte` for byte sources of roles 4/8) and
  9 perf rows (calc/calcopt nopeep +50, tbool, tfland, tlongphi, tnddecay, tpebool): cause = pass 11 compared the
  alternative with the UNREFINED incumbent; `mir_refine_selected_homed_candidate` runs after the loop and made the
  incumbent's final code shorter (calc is_digit 40 -> 31 lines). FLIP gate proto5: 43 -> 31 rows, 21 removed, the 9
  parent rows NEW (`rows-flip1.txt`, `rowcmp.py`).
* proto6 (`proto6.patch`): normalized-byte guard, anonymous-nop compaction between const and its binary (role 32),
  pass 11 refines the incumbent first and the alternative before comparing; comparison on jump-threaded copies.
* 22:25 proto7 (`proto7.patch` = proto6 + reject candidates with more instructions (peep caveat: tnddecay byte_plane
  was faster nopeep but lost after dccpeep)). GATES: PARENT `gate-par2.log` = GATE full PASS (0 rows, unit PASS);
  FLIP `gate-flip2.log` = 43 -> 23 rows, 20 removed, 0 NEW (`rows-flip2.txt`). VERDICT GO reached.
  Next: RG --stats parent vs base (tests + corpora), oracle, timesplit, improved-rows scratch runall, report.
* 23:10 RG proto7 (`rg-par1.log`): 13690 files x 6 modes, only .mac DIFFs (17937), rc/out/err identical, -g identical,
  plain 3587 files changed, larger 0, net -32313 lines; 118 tests files change. proto8 (calls keyed per exit, lets
  tgenedge divide pass segment dominance) = same 23 flip rows (`gate-flip3.log`, divide rejected by the
  instruction-count rule; with DCC_S7F_ALLOWMORE it is accepted but 497 lines, not the parent's 447) -> FINAL = proto7;
  trees reverted to proto7. Next: timesplit, oracle (gen2 + S3p7c/mut), improved rows, report.
* 23:59 DONE. proto7b (= proto7 with role 32 off by default; `proto7b.patch`, both trees): parent gate PASS
  (`gate-par4.log`), flip 43 -> 25 rows, 0 NEW (`gate-flip5.log`, `rows-flip5.txt`; gate-flip4 had role 32 by mistake:
  23 rows), timesplit PASS total 1.132 (`time-par2.log`);
  oracle (proto7) REGRESSION 0; improved rows `improved-rows.txt`. Report `~/dcc-plan/reports/S3p7f.md` written, verdict GO.
  Nothing running.
