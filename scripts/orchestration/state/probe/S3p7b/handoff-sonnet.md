# S3p7b Phase 0 handoff (partial; nothing in reports/S3p7b.md)

## Worktrees (all detached at a143ec68)
- /home/dave/dcc-wt/s3p7b-base: clean parent, BUILT (dcc ok).
- /home/dave/dcc-wt/s3p7b: created, NOT built, untouched (hardening-only tree, flip OFF).
- /home/dave/dcc-wt/s3p7b-flip: flip + USE + fixes ported BY HAND (s7a.patch --3way conflicted in
  dcc_ast.h/dcc_ast_build.c/dcc_s3p1.c; `rec` and `s3p1_reader_local` already exist on main, so only added:
  s3p1_ident_sym (flip) + s3p1_ident_use (USE, struct-typed skipped, g_ast_arena only) appended to dcc_s3p1.c,
  decls in dcc.h, `is_view` in struct Sym + decl_fill_sym_view, mir_object_eligible is_view guard, F2 in
  mir_ident_symbol hidden branch, assign-dest guard in AST_ASSIGN struct call, call to s3p1_ident_use in p_primary).
  Env `DCC_S7B` bits: 1 = flip off, 4 = USE off (5 == parent, MIR-identical to base on the repros).
  Scratch instrumentation ALSO in this tree (dcc_mir.c, start of mir_verify_and_dump): `DCC_S7B_DUMP=1` prints
  `;RAW` pre-promotion insns; `DCC_S7B_COMPACT=1` drops all MIR_NOPs there. The last build with COMPACT FAILS at
  runtime ("dcc: fatal: MIR emission is required"): compaction breaks something (index-based state); the tree is
  currently built with that edit. Remove or fix it before measuring. It is scratch only.
- Rule slip: I wrote the first version of the dcc_s3p1.c addition via a heredoc, then `git checkout`-ed it and
  redid it with the edit tool. All other edits used edit/create. Compiles via mk.sh/local single-file runs only
  (r1.c, r2.c, ln2.c); no private loops.

## In flight
- NONE. Gate finished.

## Q1 (done)
`gate-auto.py /home/dave/dcc-wt/s3p7b-flip S3p7b-flip full` -> log probe/S3p7b/gate-flip.log; runall log copy
probe/S3p7b/gate-flip.runall.log. Result: 153 perf regression rows, 51 apps (same count as S3p7a). All other steps
PASS. Gate runs locally in ~68 s (perf part 13 s), so it is cheap to iterate.
Apps: bint catalan cint cobint fint ln2 tarray tblkcnv tblkhide tblkptr tblkpv tblktern tblkword tc99scpe tcmpval
tenumshd terrno tfixptr tforblk tforhome tforsco tfreopen tfuzzblk tfuzzcl3 tfuzzcl5 tfuzzcl6 tfuzzcl7 tfuzzclo
tfuzzscp tgenedge tgnarly tldhexx tlmod tlmul tm tm1mu tmodp2 tpeepi tphi tpihexb tpostcmp tpromo2 tpromo32 tptrarr
tregdecl tshlcnt tstr tstring tsvbuf2 tswblk tvlaparm.

## Findings so far
- ln2 reproduced: main 250 insns (base) vs 253 (flip); `log-series-driver-schedule` accepted in base, lost in flip.
  Dumps: probe/S3p7b/d/ln2-{base,flip}/{mk.log,main.mir}.
- Mechanism pinned on the minimal repro r1.c (block `long rem`, `term[i]=rem/3; rem%=3;`): raw MIR (DCC_S7B_DUMP)
  base: `const(long 3)` retyped in place, deferred binary dc=1, nop AFTER binary; flip: extra bare `nop` (t=2)
  BEFORE the long const (an int const + widening unary folded to nop+const), none after the binary.
  r2.c (same code at FUNCTION scope on the parent, DCC_S7B=5) gives EXACTLY the flip's shape. I.e. the flip makes
  block locals lower like function locals; the 11 templates (and probably the drift) were tuned to the deferred
  path's quirks (const retyped in place, nop positions). Pure option (a) = re-emulating those deferred quirks
  for is_view idents, which keeps the deferral machinery alive (conflicts with the S3p6c deletion goal).
- Not yet done: Q2 per-template matcher lines for the other 10 apps, Q3 classification of the ~40, Q4-Q7.
- Idea being tested: a nop-compaction normaliser (flip+compact vs parent+compact perf differential would separate
  nop-only drift from real MIR change); compaction at that point crashes, needs the index/cache state found first.
- Next candidates: remove the compaction edit, rebuild, make the 11 per-app raw/final MIR diffs with
  `DCC_S7B=5` vs `DCC_S7B=0` + DCC_MIR_REPORT/DCC_MIR_MACHINE_REPORT (mk.sh in probe/S3p7a), then decide.
