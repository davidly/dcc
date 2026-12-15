# s2ax1 (missed optimization, not wrong output)

`register int i, j;` followed by `for (i...) for (j...)` in the same block (tests/mm.c, filla..fillc): the
narrowing look-aheads of the FIRST declarator run a speculative `ast_build_stmt`, whose base-type parses reset
`g_decl` (parse_base_type, dcc_types.c ~876), and `SpecParseState` restores only the three volatile fields. The
SECOND declarator therefore sees `g_decl.is_register == 0` and is never register-narrowed / for-counter-narrowed
the way `i` is (more than one declarator per `register` declaration).

Evidence: restoring the whole `g_decl` in `spec_parse_restore` (S2a experiment) changes the raw `.MAC` of
tests/mm.c in plain, -g, -gline and -fstack-check (frame -7 -> -8, `j` becomes a byte counter), so the fix changes
output and perf rows; S2a keeps the old behaviour (RG). A later batch may restore `g_decl` entirely and accept the
new (smaller) output with a perf-row update.
