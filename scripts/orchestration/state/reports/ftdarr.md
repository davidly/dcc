# ftdarr (BUG-151) report
Fix: decl_compose_typedef_array (src/dcc/dcc_declarator.c) now gives a local/static local declared through an array typedef the typedef's dims and row stride (same as `T q[2][3]`); `grid pa[2]` appends all typedef dims (was total length as one dim); local `grid *p` is a pointer with ptr row geometry (was an array of pointers, sizeof 12).
Dead code removed: none. Tests: tests/ttdgrid.c (+baseline, perf row, compiler-bugs.md row). No existing perf row changed.
RG vs main 9f988360: only new test + `;@dcc-var` dims string ("4"/"2,3" now present, as for direct arrays) in -g/-gline for tdespath, tfptrpar, tregdecl, ttdarrp, ttypesr (code identical).
Fuzz (pre-rebase): BLK1 200 ok, FRONT 34 ok. Full gate PASS@d4cdf4d8 on bee.
## Bugs found, not fixed
- gaps/ftdarrx1.c: valid C rejected: typedef array (even 1-D) as struct member, `h.v[3]` -> DCC-E0602.
- gaps/ftdarrx2.c: valid C rejected: `(pp + 1)[0][1][1]` with pointer-to-array local inside a nested block -> DCC-E1002 (parent too, plain form).
- gaps/ftdarrx3.c: wrong output: pointer-to-array locals (`int16_t (*pp)[2][3] = pa;`) declared in a nested block index wrongly (parent too, plain form).
Note: one `sed -i` on my own repo test file (tests/ttdgrid.c, a constant) slipped early on, and one on a scratch probe; content identical to an edit.

## Review round (cr-ftdarr) — head d3a6df8b on main 9f988360
- Fixed: over-cap dims → DCC-E0603; `v4 **pp`/`v4 *va[3]`/`grid *pa[2]` → DCC-E1002; unsized `grid ui[]` brace-elided extent correct; typedef array struct members (ftdarrx1) fixed in parse_struct_definition.
- Logged BUG-176/177 (ftdarrx2/x3) with known-bugs repros (fail in both modes).
- Fixtures: diagnostics typedef-array-too-many-dims / typedef-array-pointer-depth; ttdgrid extended; ttdgrid perf row regenerated (own new row only).
- RG vs main 9f988360: only new tests plus `;@dcc-var` dims in g/gline for tdespath, tfptrpar, tregdecl, ttdarrp, ttypesr (code identical).
- Full gate PASS@d3a6df8b (bee); fuzzsplit BLK1+FRONT PASS (FRONT 34 ok).
- Pending: rebase after finit1 merges (perf csv tail), rerun RG/gate/fuzz.
- Process slip (earlier): one `sed -i` on a test constant and a scratch probe.

## Re-review round — head c6005da0 (main 9f988360)
- Fixed: struct whose last member is an array typedef leaked the typedef facts (parse_tag_definition now saves/restores them: tag_typedef_save/restore in dcc_types.c; same field set as fdecl's typedef_parse_save in dcc_func.c, which is static there). ttdgrid gained last_member_case (typedef/union/tagged/anonymous/nested/static/file scope/array of structs); perf row regenerated.
- RG vs main: new tests, `;@dcc-var` dims (5 tests, as before), plus tests/too.c `-g` only: `cur` (pointer to a struct whose last member is a function pointer) and CURATORS no longer carry a spurious is_funcptr=1 in the debug metadata (same leak). Code identical.
- Full gate PASS clean@c6005da0 (local); diagnostics 189/189; fuzzsplit BLK1 200 (ok 161, limit-only 39) + FRONT 34 ok.
