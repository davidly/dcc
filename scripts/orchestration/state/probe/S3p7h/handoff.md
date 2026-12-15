# S3p7h Phase 0 handoff (keep current)

## STOPPED summary (user accepted remaining rows; no report written)
- S (pass-11 per-site fold retry, S.patch, cap 8 sites): par gate PASS 0 rows; flip 20->15, removes tc99scpe x3 and tfixptr x2, no new rows.
  Per-site: tfixptr changed (6 sites) {0},{1},{0,1} adopted, all six rejected; tc99scpe pointer_for_init_sizeof (4 sites) any subset with site 0 rejected, {1},{2},{1,2},{1,2,3} adopted.
  tblkcnv: every subset rejected. The real cause is pass-1 integer acceptance (+1 byte, 120<128 T margin, helper calls costed at 32 T vs ~284 real); forcing pass 1 beats par, so about 2 rows are reachable by a policy change (untested). tfuzzcl6: no subset helps.
- R' (zero-RHS const transparency skips NOPs, dcc_mir_spilled_cfg.c), per clause on flip: zero EQ/NE (R4.patch) removes terrno nopeep with no new rows;
  R4 on S has a PASSING par gate (gate-par-R4.log, bee); the flip gate for S+R4 never ran. `+/-` len+1 clause: removes tblkpv and tregdecl nopeep but adds tfuzzscp x2 (`x + 0` site).
  fused-compare clause: removes terrno and tfixptr x2 but adds tbfcnt nopeep.
- Tipping (root of R' new rows): first-round selection compares spilled vs homed-PLAIN, and the homed-direct refine runs only after selection, so a cheaper spilled estimate can beat a homed candidate that would have been better.
- D: tforhome needs the byte `+/-` clause (BADD; gain is small, 305827->305702 vs 303102) plus a typed-u8 phi slot store/reload fix in pointer_walk (~2720 cyc). BADD also adds tfarpost/tunary rows. tenumshd/tpostcmp: not attempted.
- T (tblkptr, tblkword, tfuzzscp peep) and tfuzzcl6: not addressed. RM6 (pass 6 removes casts instead of nop) was insufficient.
- Trees: s3p7h-par/flip carry base-g+S+R4 (built). Best clean result: S+R4 = 6 rows (5 gated on flip; terrno from the probe).

Status: STARTED 2026-12-12 10:57. Brief read. Base stack = main 0d77ec67 + probe/S3p7g/base-g.patch (proto2 + D').
Trees: s3p7h-par (stack, flip off), s3p7h-flip (stack + flipview-full). Baseline flip rows: rows-base.txt (20).
Helper: pb.sh (copied logic from S3p7g/pb.sh, trees s3p7h-<x>; written with the create tool).

## Milestones
- [ ] Q1 attribution: group S per-site table (tfixptr, tc99scpe, tblkcnv, tfuzzcl6), D (tforhome, tenumshd, tpostcmp),
      R (tblkpv, terrno), T (tblkptr, tblkword, tfuzzscp, tregdecl)
- [ ] Q2 mechanisms: S (per-site fold subsets), D, R
- [ ] Q3 gates per mechanism, then rg/time/oracle on the final stack
- [ ] Q5 report /home/dave/dcc-plan/reports/S3p7h.md

## Notes
- Row apps rebuilt with pb.sh on par/flip: numbers reproduce rows (b/<tree>-<app>-<mode>/).
- Per-function (fsz) attribution par->flip lines: tfixptr changed 236->237; tc99scpe pointer_for_init_sizeof 87->93;
  tblkcnv _complement 183->187 (_negative_short 49->39 better); tfuzzcl6 compare_wide_member 219->235,
  compare_shared_member_name 391->399, used_step_bool peep 150->152 (others smaller); tforhome counter_in_block 86->91;
  tenumshd for_uchar 33->48; tpostcmp scoped 43->46; tblkpv/terrno _main nopeep only; tblkptr return_char_inc/dec;
  tblkword block_expr 47->56; tfuzzscp narrow_to_array 70->77, shadow_union_array 95->105; tregdecl three_rows.
- Pass-11 decisions (DCC_MIR_COST_REPORT): tblkcnv complement adopted par / rejected flip; tfixptr changed rejected flip;
  tc99scpe pointer_for_init_sizeof rejected both; tfuzzcl6 4 compare fns rejected both, used_step_narrow rejected flip.
- Scratch tree /home/dave/dcc-wt/s3p7h-probe = stack + flipview-full + scratch knobs (DCC_S7H_SITE mask, DCC_S7H_FN,
  DCC_S7H_LIST) in mir_scan_implicit_conversions. NOT landable; for per-site attribution only.
- S per-site (probe, sites.sh): tfixptr changed (6 sites) masks 1/2/3 adopted, full rejected; tc99scpe
  pointer_for_init_sizeof (4 sites) masks 2/4/6/10/12/14 adopted, any mask with site0 rejected; tblkcnv every subset
  rejected; tfuzzcl6 no subset helps.
- tblkcnv real cause = pass-1 (integer) acceptance: complement candidate 343B/177i/1986T/1 helper(32T) vs incumbent
  342/184/2074/2 helpers(64T): fails by +1 byte and 120<128 T margin. Forcing pass 1 -> 14148/14567 vs par 14310/14709.
- R' (dcc_mir_spilled_cfg.c mir_const_is_transparent_zero_rhs_operand skips NOPs between const and binary), per clause
  on flip: bit4 zero EQ/NE -> 19 rows (-terrno), 0 new. bit2 +/- len+1 -> -tblkpv -tregdecl but +tfuzzscp nopeep cyc,
  +tfuzzscp peep bytes (site `x + 0` in literal_subscript_shift). bit1 fused compare -> -terrno -tfixptr x2 but
  +tbfcnt nopeep. All = 18 rows with 3 new.
- Tipping: R' only improves the spilled emitter; first-round selection is spilled vs homed-PLAIN, homed-direct refine
  happens after selection, so a cheaper spilled estimate can beat a homed candidate that would end up better
  (tfuzzscp literal_subscript_shift spilled 1766 vs homed 1766.5; tbfcnt main 2329 vs 2343).
- RM6 (pass 6 removes casts instead of nop) -> tblkpv nopeep 14623, not enough; dropped.
- BADD (byte +/- clause) -> tforhome nopeep 305827->305702 only (base 303102); remaining gap = pointer_walk typed u8 phi
  `i--` slot store/reload ~2720 cycles; plus RNOP+BADD adds tfarpost/tunary rows. Dropped.

## Landable patches (each on base-g.patch)
- S.patch (pass 11 per-site retry, cap 8 sites): par gate PASS 0 rows (gate-par-S.log); flip 20 -> 15
  (-tc99scpe x3, -tfixptr x2), 0 new (rows-flip-S.txt). s3p7h-par and s3p7h-flip now carry S.
