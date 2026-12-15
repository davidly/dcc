# Brief: finit1 (BUG-107, BUG-108, BUG-109: multi-dimensional array designators and 2-D arrays of structs)

Read `~/dcc-plan/briefs/F-common.md` first (and through it `~/dcc-plan/worker-template.md`), then this brief.

- Batch: **finit1**. Type: fix batch. Worktree `/home/dave/dcc-wt/finit1`, branch `bind/finit1`, base `main` `aa047ccb`.
- Focus apps: `tbrstr tblkini tblkcl tcapblk tc89ini` (use the closest existing initializer tests: `ls tests | grep -i ini`; the focus list
  is comma separated existing test names). Fuzz windows: `BLK1 BLK2 FRONT`. Reserved test names: `tmdarr1` (BUG-107), `tmdarr2` (BUG-108),
  `tmdarr3` (BUG-109). Bug numbers if you must park something: BUG-160..164.

## The bugs (host-valid reproducers `tests/known-bugs/bug107.c`, `bug108.c`, `bug109.c`; earlier captures `~/dcc-plan/gaps/b10bx1..3.c`)

All three are VALID C that dcc rejects. Local initializer code is `dcc_decl.c` (error at ~line 437 "multi-dimensional array initializer
designator unsupported"), file-scope initializers are `dcc_global_init.c`; the AST side of local initializers is `dcc_ast_capture.c`.
Read how B10b (commit `4ffce6ee`, `git show 4ffce6ee --stat`) did chained designators for local struct arrays and extend the same single
path rather than adding a second one.

- **BUG-107** `int16_t a[2][2] = { [1][0] = 3 };` -> `DCC-E1107 expected '='` (two-level designator on a multi-dimensional array).
- **BUG-108** `struct T t = { .m[1][0] = 3 };` with member `int16_t m[2][2]` -> `DCC-E1002 multi-dimensional array initializer
  designator unsupported`, at one level (`.m[1] = {...}`) or two. Also `[i].m[j][k]` chains and unsized forms.
- **BUG-109** `struct P w[2][2] = {{{1,2},{3,4}},{{5,6},{7,8}}};` local -> `DCC-E1003`, file scope -> `DCC-E1103`.

## Acceptance
- All three reproducers build and run correctly, local AND file scope (`static` and global), `-g` clean, peep and nopeep; add cases in the
  three reserved tests: partial/zero-filled rows, designated row then positional continuation (`{ [1][0] = 3, 4 }`), nested designators
  inside struct members, arrays of arrays of structs, `char` 2-D arrays with string rows, `const`/`static`, unsized outer extent
  (`a[][2]`) with designators (extent from the largest designator), 3-D arrays, and a diagnostic check that an out-of-range designator is
  still rejected (assert existing diagnostic behaviour with a fixture only if it already exists).
- Output of programs that already compiled must not change (RG identical except the new tests; `tests/known-bugs` repros for these three
  are promoted and removed). No existing perf row changes.
- Do not touch string-length diagnostics or the local struct 2-D char member string rows (sibling `finit2`), nor call arguments (`fcall`).
  Share `dcc_decl.c` / `dcc_global_init.c` cleanly: keep hunks local, rebase often.
