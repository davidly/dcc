# Brief: fdecl (BUG-110 + BUG-111: the narrowing look-ahead leaves declarator state clobbered)

Read `~/dcc-plan/briefs/F-common.md` first (and through it `~/dcc-plan/worker-template.md`), then this brief.

- Batch: **fdecl**. Type: fix batch. Worktree `/home/dave/dcc-wt/fdecl`, branch `bind/fdecl`, base `main` `aa047ccb`.
- Focus apps: `tblkshd tblkhide tblkbind tblkstor tc89decl mm`. Fuzz windows: `BLK1 BLK2 FLT FRONT`. Reserved test names: `tregdecl` (BUG-110),
  `tdbgmeta` (BUG-111; if a `.c` run test cannot see `;@dcc-var` metadata, add a `scripts/tests/test_*.py` case instead, in an existing
  test file where one fits). Bug numbers if you must park something: BUG-150..154.

## The bugs (read `~/dcc-plan/gaps/s2ax1.md` and `~/dcc-plan/gaps/s2ax3.md`, repro `~/dcc-plan/probe/S2a/cr/r2.c`)

The narrowing look-aheads (`try_narrow_*`, `dcc_func.c`, ~2580-2830) run a SPECULATIVE `ast_build_stmt`. `SpecParseState`
(`spec_parse_save/restore`) restores only part of the parser state they clobber, deliberately (S2a kept parity with the old behaviour):

- **BUG-110** (missed optimization): `register int i, j;` ... the speculative base-type parses reset `g_decl` (`parse_base_type`,
  `dcc_types.c` ~876); only the three volatile fields are restored, so the SECOND declarator sees `g_decl.is_register == 0` and is never
  register/for-counter narrowed (tests/mm.c `filla..fillc`: frame -7 vs -8, `j` is not a byte counter).
- **BUG-111** (wrong `-g` metadata): `g_ptr_array_*` (nested `int (*pa)[4];`) leaks out of the probe into the `;@dcc-var` line of a
  later scalar local (`"n" ... 8 0 "4"` instead of `... 8 0 ""`). The typedef/direct function-pointer prototype globals
  (`g_typedef_*proto*`, `g_funcptr_*proto*`, `g_funcptr_return_type`) are clobbered the same way (S2a found no output difference for
  the direct ones; the decision was to fix the whole family together, with a metadata test).

## What to do

Make the speculative look-ahead truly side-effect free on the declarator parser state: save and restore the WHOLE of `g_decl`, the
`g_ptr_array_*` family, and the typedef/direct function-pointer prototype globals in the probe (a snapshot capture/restore already
existed for the prototype globals before S2a: `git show 3f8af3b9:src/dcc/dcc_func.c`, `funcptr_prototype_snapshot_capture/restore`;
`copy_funcptr_prototype_snapshot_to_sym` still has the capture side), or better, find the one root (the base-type parse resetting
`g_decl` inside the probe) and fix it there if that is simpler and exact. Delete the "INTENTIONALLY left clobbered" comment block and
anything orphaned. Check `try_narrow_*` callers, the three identical restore sites, and that nothing relied on the leak (RG tells).

## Expected output change and perf policy (fdecl is allowed to change some existing rows)

RG must show differences ONLY in: (a) programs with a multi-declarator `register` declaration or `for` counters that become narrowed
(BUG-110) in any mode, and (b) `-g`/`-gline` `;@dcc-var` lines of programs with a nested pointer-to-array/funcptr declaration followed by
a scalar (BUG-111). List every changed file and classify it (a)/(b). Every changed program that has a perf row must be no worse in
cycles AND COM size, peep and nopeep (F-common's rule); the improvement rows (e.g. `mm`) are updated in `tests/perf_baselines.csv`
with old -> new in the report. If any row would get worse (a narrowing that is not actually profitable, or a layout shift), find out
why: do not accept it. Prove correctness of the newly narrowed programs against the host compiler (runall and the BLK1/BLK2/FLT
windows are the net; the byte-safety analysis is unchanged, only its eligibility changes).

## Notes
- `s2c1` (the decision-gate worker) builds a bind-time copy of this declarator path and was told your fix may land first; keep the
  `DeclEnv`/`LocalDeclResult` interfaces from `dcc.h` as they are (no signature changes).
- Add `tregdecl` cases: `register int i, j;` / `register int a, b, c;` with for-counter loops, mixed `register` and non-`register`
  declarators, `register` in nested blocks, a byte-unsafe second declarator (must stay wide: address taken, used as an index > 255,
  etc.), and the BUG-111 repro (via the script test).
