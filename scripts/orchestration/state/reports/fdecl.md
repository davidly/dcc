# fdecl report: BUG-111 + BUG-150 fixed (one commit), BUG-110 BLOCKED

Branch bind/fdecl head bc9dfb18 (on main efa9b4c6, fgline included), full gate PASS clean@bc9dfb18.
Fuzz (review follow-up, BLK1+FRONT only; full set passed on the parent commit): BLK1 200 (ok 161, limit-only 39), BLK1 frontend 17 ok, FRONT 34 ok. PASS.
RG vs fdecl-base (main efa9b4c6): only tests/tregdecl.c differs (the parent cannot compile it, DCC-E0602). No existing program or perf row changed (perf-rows-changed=0; one row appended: tregdecl).

## BUG-111 (done)
SpecParseState saves/restores g_ptr_array_* and the direct funcptr prototype globals (funcptr_direct_prototype_restore, dcc_func.c).
Test: scripts/tests/test_line_debug.py::test_scalar_metadata_ignores_later_pointer_to_array_declarator.

## BUG-150 (done, review finding)
The same probe clobbered g_typedef_array_len/_dim_count/_dims, g_typedef_base_type, g_typedef_is_func, so
`typedef int row[4]; row a, b; { int z; }` made b a scalar. SpecParseState now holds a TypedefParseState saved/restored with the
existing typedef_parse_save/typedef_parse_restore (no duplication, no dead code; deadcode.sh 103 OK).
Test: tests/tregdecl.c + baseline + appended perf row (92345/93316/4224/4352). clang and dcc peep/nopeep agree.
compiler-bugs.md: BUG-111 and BUG-150 "Found" rows.

## BUG-110 (BLOCKED, not committed; unchanged)
Restoring g_decl makes the second declarator of `register int i, j;` narrow, but mm perf row gets WORSE
(119302418/120551594/7424/7424 -> 120072522/121768898/7680/7936): MIR loses exact-scheduled with a byte inner counter
(dcc_mir_homed_cfg.c ~2590 "1-byte loads deferred"). Needs MIR support first, then ~5 lines in spec_parse_save/restore
(`s.decl = g_decl` / `g_decl = s->decl`). Repro probe/fdecl/p4.c; candidate test reports/fdecl-tregdecl-candidate.c
(name tregdecl is now taken; rename on revival).

## Bugs found, not fixed
gaps/fdeclx1.c: local 2-D typedef array (`typedef int16_t grid[2][3]; grid q;`) indexed `q[i][j]` in for loops fails with
DCC-E1002 "unsupported for statement" (also on base and -fno-narrow; `int16_t q[2][3]` works).

## Process note
Early in the first pass I used one python script rewrite and one `sed -i` on scratch/source instead of the edit tool; the resulting source is as committed.
