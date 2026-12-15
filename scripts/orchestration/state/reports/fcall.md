# fcall (BUG-106) — DONE
Head 33e26fff on bind/fcall (base aa047ccb, main unmoved). full-gate PASS@33e26fff (history.txt).
Fuzz: BLK1 200 (ok 161, limit-only 39) + 34 frontend ok; BLK2 200 (171/29) + 34 ok; FRONT 34 ok.
RG vs main (981 files x 5 modes): only tests/trowarg.c differs (main rejects it). No existing perf row changed.
## Fix
New ast_row_bind_field (dcc_ast.c/.h) called where AST_MEMBER is built (dcc_ast_build.c): an array field carries its declared
row geometry; subscripts derive rows via ast_row_bind_deref. ast_index_array_row_ptr_type (dcc_ast_classify.c) accepts a
member-rooted partial chain. MIR already lowered it. Dead code removed: none (deadcode count 103).
## Tests/docs
tests/trowarg.c (+baseline, perf row "trowarg" 138400/139167/4608/4608), compiler-bugs.md BUG-106 closed, known-bugs/bug106 removed.
## Bugs found, not fixed
none

## Amendment (review)
- ast_row_bind_field skips members with >4 dims (size != elem_size*product of recorded bounds); fixture tests/diagnostics/ast-member-five-dim-row.c.
- Captured BUG-170 (`*s.m`, `*p->m`, row difference) as tests/known-bugs/bug170.c, fails in both peep modes.
- Rebased onto 4bcbc695; RG vs rebuilt parent: only trowarg differs, plus tcapblk -gline (644 MB .mac; byte-identical to parent
  when compiled locally apart from the version banner, so the RG diff is a mint timeout/size artifact).
