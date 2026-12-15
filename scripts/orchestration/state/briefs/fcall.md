# Brief: fcall (BUG-106: a row of a two-dimensional array member passed as a call argument)

Read `~/dcc-plan/briefs/F-common.md` first (and through it `~/dcc-plan/worker-template.md`), then this brief.

- Batch: **fcall**. Type: fix batch. Worktree `/home/dave/dcc-wt/fcall`, branch `bind/fcall`, base `main` `aa047ccb`.
- Focus apps: `tblkmemb tblkcall tc89decl` plus the closest existing struct-member/call tests (`ls tests | grep -i -E "memb|call|arr"`; comma
  separated existing test names). Fuzz windows: `BLK1 BLK2 FRONT`. Reserved test names: `trowarg`. Bug numbers if you must park
  something: BUG-170..174.

## The bug (host-valid reproducer `tests/known-bugs/bug106.c`; earlier capture `~/dcc-plan/gaps/b10ax1.c`)

`printf("%s\n", t.m[0]);` with `struct M { char m[2][3]; int x; } t;` (a row of a two-dimensional array MEMBER used as an argument that decays
to `char *`) is rejected: `DCC-E1002 unsupported expression statement near ...` (the statement support gate refuses it, so the AST builder
never gets to lower it). Printing element by element works. Find where the gate (`ast_call_arg_supported`, `ast_stmt_supported`,
`dcc_ast_support.c` / `dcc_ast_classify.c` / `dcc_ast_capture.c`) and the row-address lowering disagree for a member base, and make the
member-of-2-D-array row decay like the plain 2-D array row (`m[0]` for `char m[2][3]` local/global already works). Bind the row geometry
from the member's declared type at AST build (the B2/B4 work bound pointer-to-array rows the same way: `git show b402defe --stat`); add
no name-based recovery and no fallback path.

## Acceptance
- The reproducer builds and runs, local AND global struct, `p->m[i]` through a pointer, `s.m[i]` with constant and variable `i`, nested
  struct members (`o.in.m[1]`), arrays of such structs (`arr[k].m[1]`), arguments to `printf`, `strlen`, `strcpy`, user functions
  taking `char *` and `const char *`, an initializer `char *r = t.m[1];`, an assignment `r = t.m[0];`, and pointer arithmetic on the row
  (`t.m[1] + 1`); also `int`/`short` 2-D members. peep and nopeep, `-g`.
- Output of programs that already compiled must not change (RG identical apart from the new test); no existing perf row changes.
- Out of scope (the plan fixes them later in S3/S4): rows of a CALL RESULT, `(char *)c[1]`, by-symbol row recovery.
