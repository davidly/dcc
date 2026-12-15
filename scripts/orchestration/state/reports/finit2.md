# finit2 report (BUG-104, BUG-105)
Commit: bind/finit2 (see head). Base main aa047ccb (not moved at the end).

## Fixed
- BUG-104: `char a[N] = "..."` longer than N (plain, braced, concatenated, file scope, local, static, compound literal) is DCC-E0903
  "string initializer too long for char array". Local: dcc_decl.c parse_auto_char_array_string_initializer; file scope:
  dcc_global_init.c parse_global_init_list (compound literal was already diagnosed). Exact fit (no NUL) and unsized stay valid.
- BUG-105: dcc_decl.c new parse_auto_member_char_row_string(), called from the row loop of
  parse_auto_struct_array_field_initializer_level; uses read_char_array_string_initializer + capture_local_string_initializer.
  Handles plain/braced/mixed rows, designated `[1] = "xy"`, 3-D members, nested structs, struct arrays.
## Dead code removed: none (deadcode.sh 103 entries, unchanged).
## Tests
tests/tstr2d.c (+baseline, perf row appended), tests/diagnostics/string-initializer-too-long-array.c (+baseline); bug104/105 removed from
tests/known-bugs; compiler-bugs.md sections/rows closed, two "Found" rows added. No diagnostics matrix exists in the repo.
## Results
- RG vs main aa047ccb: only the two new tests differ (20 diffs, all in new files). No corpus program relied on truncation.
- Full gate PASS on bee (4bcbc695). Fuzz BLK1 (1 INVALID generator, 39 limit-only, 160 ok), BLK2 (29 limit-only, 171 ok), FRONT 34 ok.
- perf rows changed: 0.
## Bugs found, not fixed
none
