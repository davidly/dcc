# fenum (BUG-191/192)
Bound at build: p_primary sets AstNode::hides_enum when no symbol resolves the identifier, its spelling is an enum constant and ast_bind_declares_ident() (innermost visible bind record of any kind) is true. All node consumers use ast_ident_enum_index() (fold, MIR lowering, unresolved-base, value class, body independence, ast_ident_is_const, ast_value_is_plain_int). Block enumerator now also beats an outer function variable/parameter (dropped find_sym guard).
Dead code: none orphaned (deadcode 103).
Tests: tenumshd (new), tenumsh1/tenumsh2 (promoted from bug191/bug192), perf rows appended, compiler-bugs.md updated.
Gate: ed4a2ede full PASS clean. RG (plain and DCC_BIND_AUDIT=1): only tenumsh1/2/shd differ. Fuzz BLK1 161 ok/39 limit-only (the former invalid seed is ok), BLK2 171/29, FRONT 34. MIR ctest 7/7, ASan/UBSan clean.
Not fixed: token-level sizeof (dcc_symbols.c) and parse-time enum users unchanged. A bind barrier (give-up span) leaves the old behaviour.
## Bugs found, not fixed
none

## Round 2 (cr-fenum BLOCKING) -> head 1ae6f64f
- Blocker fixed: each block enumerator records the bind-scope mark at its declaration; ast_block_enum_value rejects it when a newer overlay record (for-init, nested decl) declares the spelling. n013/n014 + pr4 family (24) now ok.
- Other E1002/wrong-value cases (g2100, g0184, g2078, l182, k183, w002, w003, a184, b184): const initializer naming a param/local read a same-spelled file-scope enumerator in dcc_fold.c (parent right only by value coincidence; c1/c2/c3 reduced are BAD on the parent). Fixed in the same commit (enum_file_count set at function start; fold yields to a visible local).
- Recheck vs parent: 464 small programs + 2600 gr2 programs: 0 parent-ok/new-wrong. 21 parent-BUILDFAIL(E1002)/new-wrong remain, plus 1089 parent-BAD/new-ok improvements.
- Residual (pre-existing, parent identical): block enumerator vs param inside a nested block's declaration initializer (`int y = m;`), gap ~/dcc-plan/gaps/fenumx1.c (d16). Accounts for g0093-type cases.
- Gate full PASS clean @1ae6f64f; RG env unset and DCC_BIND_AUDIT=1: only tenumsh1/tenumsh2/tenumshd differ (one tcapblk -gline flake on a loaded first run, identical output when compiled directly and on rerun); fuzz BLK1 160 ok/39 limit/1 INVALID (mint host-oracle, compiler-independent, repeats), BLK2 171/29, FRONT 34; MIR ctest 7/7; ASan/UBSan clean; deadcode 103; perf diff no '-' lines.

## Round 3 -> head b21abf7a
Stale-param blocker: enum_file_count is now cleared at function end (locals table keeps finished params). New fixture tests/tenumshf (file-scope uses after functions with same-named param/K&R/local/for-init/static, prototypes). Reviewer repros fs/fs2 (23): 0 parent-ok/new-bad. Gate full PASS clean, RG (both modes) only tenumsh1/2/d/f, fuzz BLK1 161/39, BLK2 171/29, FRONT 34, ctest 7/7, ASan clean, deadcode 103.
