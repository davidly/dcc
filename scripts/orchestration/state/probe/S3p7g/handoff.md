# S3p7g Phase 0 handoff (keep current)

Status: STARTED 2026-12-12 09:46. Read brief, template, README.tools, S3p7f, S3p7f1, S3p7e Q3.
Trees: s3p7g-par (main 0d77ec67, clean, built), s3p7g-flip (main + flipview-full.patch, built).
Baseline flip rows: gate-flip0.runall.log (25 rows).

## Milestones
- [x] Q1 attribution tgenedge / tswblk (per function)
- [x] Q2 candidates: chose (C/E) mir_fold_wide_add_extensions (dcc_mir.c, unconditional in
      mir_verify_and_dump after promotion) + (D) IY slot access model: MIR_CONST counts its def only.
      proto1.patch (57 LOC). Single-app: parent tgenedge peep 2,651,417 nopeep 2,840,048 (improved, `wide`);
      flip tgenedge = same as parent proto; flip tswblk peep 19,254 nopeep 21,003 (all 5 rows gone).
- [x] Q3 proto1 parent gate FAIL (gate-par1.log): pint nopeep/peep (+cycles, +384 B) from the
      fold (scan_number `v*10 + c - '0'`, signed c -> specialized byte code lost);
      tstrval nopeep (+486 cyc, +128 B) from the IY const rule (assign_member/nested consts
      are read back from the IY slot).
- [x] Q4 exclusion round (the only one) = proto2.patch (51 LOC): IY rule dropped; fold moved to
      new gated normalization pass 12 (integer_changed, accepted only if dominates && stream better).
      Single-app: pint/tstrval = base exactly; tgenedge parent improved, flip tgenedge rows removed.
      tswblk peep expected to stay residual (+3.51 %).
- [x] Gates on proto2 (gates3): PARENT gate-par2.log full PASS, 0 regressing rows, unit PASS.
      FLIP gate-flip2.runall.log: 21 rows (was 25): the 4 tgenedge rows REMOVED, 0 new, the other 21 identical
      numbers (tswblk peep 19,254 -> 19,930 remains).
- [x] rgsplit --stats par vs base: only .mac, 10 files smaller (8 plain), 0 larger, rc/stdout/-g identical (rg-stats.log).
- [x] Flip gate proto2+D' (gate-flip3.log): 21 -> 20 rows, tswblk peep removed, 0 new. Flip tree left as flip+proto2+D'.
- [x] timesplit --tests: TIME PASS, total 0.988, max 1.128 (time.log).
- [x] Q5 report final: /home/dave/dcc-plan/reports/S3p7g.md. VERDICT GO-WITH-CHANGES (tgenedge 4 rows removed by
      proto2.patch, 0 parent rows; tswblk peep +3.51 % residual -> batch 2 D', flip-gated 0 new rows, parent gate pending).
      Nothing running; orphan build dirs of the lost gates2 run removed from s3p7g-par/build. PHASE 0 DONE.
- [x] Report written: /home/dave/dcc-plan/reports/S3p7g.md (all placeholders filled).
- [x] Focused shapes w/twa.c, w/twr.c: fold fires on parent (wa/ws/wc smaller), chk.sh SAME peep+nopeep.
- [x] Follow-up probe D' (iyprobe-dprime.patch, NOT landable/not parent-gated): const uses by MIR_BINARY not counted
      in IY access count. Applied on s3p7g-flip (flip+proto2+D'), built: tswblk peep 19,254 nopeep 21,003; tstrval = base.
      Plan: flip gate with D' while timesplit runs remotely (only flip-tree data; no 2nd parent exclusion round).
- [x] Q5 verdict/report (see the final entry below)

## Notes
- pb.sh <app> [trees] reproduces baseline exactly (cycles printed with "80" prefix).
- tgenedge: only `divide` differs. 6 identical sites `(unsigned long)q*D + r`:
  flip has an explicit unary `(ulong)r` between v18=__lmul result and the add,
  so v18 is spilled to a backend slot and the add goes through
  mir_wide_word_add_handoff (~235 T vs parent push/adc ~124 T). F2 fold is
  all-or-nothing per function and its folded candidate (all v15/v20/v23 sites)
  is worse -> rejected on both trees.
- tswblk peep: only `_loop_cases`. Flip MIR uses untagged byte const + separate
  word const, so the phi-slot of `i` is all-word -> mir_choose_iy_register_slot
  picks IY. nopeep: flip faster (-275). peep: IY blocks dccpeep
  word_loop_var_bc (BC loop var + direct compare) -> +3.5 %.
