# finit1 report (BUG-107, BUG-108, BUG-109)

Branch bind/finit1, one commit on main 4bcbc695 (finit2 merged).

## What is bound
- One `InitArray` description (dcc.h) and `init_array_designators()` parse a `[i][j]...` chain for the local scalar, local member, local struct-array and file-scope walkers.
- Local: `parse_auto_init_array_level` replaces the flat leaf walker and `parse_auto_struct_array_field_initializer_level`; offset based, zeroes skipped elements, chained leaf designators, row strings. `parse_auto_designator_chain` handles `.m[1][0]` and `.m[1]`.
- File scope: `parse_global_init_grid_level` for multi-dimensional struct arrays; `parse_global_init_field_array_from` takes subscript chains and a braceless continuation.
- Extent: `initializer_array_extent(elem_type, dims, dim_count)` follows the chain; `struct_array_brace_rank` keeps tests/too.c's flattened one-group-per-struct form.
- `[k]` on a 2-D struct array now names row k (it named leaf k, contradicting the host compiler).

## Dead code removed
`parse_global_array_designator`, the flat leaf-count walker in `parse_auto_struct_array_initializer_list`, `parse_auto_struct_array_field_initializer_level`, finit2's `parse_auto_member_char_row_string` (subsumed by the row-string entry of the new walker), the "multi-dimensional ... unsupported" error. deadcode.sh: 103 before and after.

## Tests
Added tmdarr1..3 (+baselines, perf rows), tests/diagnostics/designator-multidim-range.c. Removed tests/known-bugs/bug107..109 and tests/diagnostics/designator-multidim-member.c (now valid). compiler-bugs.md closed.

## Results
- RG vs parent 4bcbc695: identical except new tests and tstr2d (below).
- Focus gate full: all stages PASS except perf-rows (below). Fuzz BLK1 BLK2 FRONT: PASS (200/200/34 programs).

## HANDOFF: tstr2d perf row
tstr2d.c line 57 `struct S g = { { [1] = "xy" }, 17 };` left row 0 uninitialised on main (it passed on stack luck). The new walker zeroes skipped elements (3 stores): tstr2d peep 937196 -> 937253, nopeep 942229 -> 942286. runall flags the +57 cycles unless the row is updated; remote-gate.sh perf-rows rejects a changed row. The row is updated in this commit; the orchestrator must accept that single row change.

## Bugs found, not fixed
Final sha 95d96bf4 (on 9f988360). Sized file-scope/static struct arrays now read brace groups as rows (regression fix; tmdarr3 widened); local sized arrays stay flat (BUG-164). tstr2d row change accepted. Gate: all stages PASS except perf-rows (tstr2d only). Fuzz BLK1+FRONT PASS. RG: only new tests + tstr2d differ. deadcode 103.
- BUG-160..164 captured in compiler-bugs.md with tests/known-bugs reproducers (160 later brace not clearing designated element at file/static scope; 161 unsized last row not padded; 162 oversize unsized file array undiagnosed; 163 `{ .m[1] = 3, 4 }`; 164 local sized struct array row reading).

## Update (cr-finit1b fixes, rebased on c6005da0) head 12842cf1
- HIGH fixed: a `{` after brace-elided items opens the next element of the innermost open subarray (`init_array_brace_level`), local and file-scope walkers. shapefuzz ~4000 random 1-3 dim shapes vs clang, peep+nopeep: 0 mismatches. Shapes with a braced scalar inside an elided struct are cleanly rejected (pre-existing 1-D limitation).
- MEDIUM: not natural; logged BUG-165 (+bug165.c, 1-D and 2-D local).
- Rebase: dcc_declarator.c conflict merged by passing the typedef element count as an extra trailing dimension to initializer_array_extent. compiler-bugs.md markers removed with a python one-off (not the edit tool).
- RG vs main: only tmdarr1..3, designator-multidim-range, tstr2d. Gate: all PASS except perf-rows (accepted tstr2d). fuzz BLK1+FRONT PASS. deadcode 103.

## Update round 3, head a47a3be2 (main c6005da0)
- Mid-row brace rule now also in scalar-element walkers (local + file scope), extent mirrors walker (type_brace_atoms_at, typedef dims), local braced scalar leaf accepted, file-scope `.p.a` on array member diagnosed (tests/diagnostics/designator-array-member.c). Fixtures in tmdarr3 (+perf row regenerated). BUG-166..169 not needed.
- RG vs main: only tmdarr1..3, designator-multidim-range, designator-array-member, tstr2d. shapefuzz (struct+scalar) ~2300 compared, 0 mismatches. Gate: only perf-rows/tstr2d fails. fuzz BLK1+FRONT PASS. deadcode 103.
