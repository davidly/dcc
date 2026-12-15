# Brief: finit2 (BUG-104, BUG-105: string initializer length diagnostic; local struct with a 2-D char member and string rows)

Read `~/dcc-plan/briefs/F-common.md` first (and through it `~/dcc-plan/worker-template.md`), then this brief.

- Batch: **finit2**. Type: fix batch. Worktree `/home/dave/dcc-wt/finit2`, branch `bind/finit2`, base `main` `aa047ccb`.
- Focus apps: `tbrstr` plus the closest existing string/initializer tests (`ls tests | grep -i -E "str|ini"`; comma separated existing
  test names). Fuzz windows: `BLK1 BLK2 FRONT`. Reserved test names: `tstr2d` (BUG-105, a runnable test); BUG-104 is a DIAGNOSTIC fixture
  (see F-common: `tests/diagnostics/`, name it e.g. `str-init-long.c` after checking existing names). Bug numbers if you must park
  something: BUG-165..169.

## The bugs (host-valid reproducers `tests/known-bugs/bug104.c`, `bug105.c`)

- **BUG-104** (missing diagnostic): a string initializer longer than a one-dimensional `char` array is not diagnosed: `char a[2] = "abc";`
  at file scope emits three bytes for a two-byte object; the local and braced forms (`char b[2] = {"abc"};`) silently truncate. The nested
  forms (a struct member, a row of a 2-D array) are ALREADY rejected with `DCC-E0903 string initializer too long for char array ...`
  (`dcc_decl.c` ~403, `dcc_global_init.c` ~985, ~1561; `dcc_diag_emit.c` ~195 maps the message to E0903). Make the plain, braced, local,
  file-scope and `static` forms all report the same diagnostic with the same wording style (the reproducer's header says
  `DCC-EXPECT-ERROR: string initializer too long for char array`). C allows `char a[3] = "abc"` (no NUL) and `char a[4] = "abc"`; keep both
  accepted, also `char a[] = "abc"`, wide-char arrays as they are today. **If any corpus program (`tests/*.c`, `tests/extended-tests`,
  fixtures) now fails because it relied on the truncation, do NOT edit the fixture to hide it: report BLOCKED listing them** (RG shows
  them as `rc` DIFFs).
- **BUG-105** (wrong result): a LOCAL struct with a two-dimensional `char` member initialised with plain string rows stores the string
  addresses instead of the characters: `struct S s = { {"ab", "cd"}, 7 };` (`s.m[0][0]` is an address byte). File scope and braced
  rows (`{ {{'a','b',0},{'c','d',0}}, 7 }` or `{ {{"ab"},{"cd"}}, 7 }`) are correct. Fix in the local initializer path; read B10a
  (`git show 97908364 --stat`), which made one string reader serve every array context: extend that reader/path, do not add a second one.

## Acceptance
- BUG-104: every form diagnosed with E0903 and the exact message above; the accepted forms above still compile with unchanged output
  (RG identical apart from the intended new diagnostics, none expected in the existing corpus). Diagnostic fixture with host-proven
  baseline per `tests/known-bugs/README.md`; a diagnostics matrix entry if the repo has one for fixtures like it.
- BUG-105: `tstr2d` covers local, static local, file scope, nested struct members, arrays of such structs, rows shorter and longer than the
  row (the longer ones diagnose per BUG-104), mixed plain/braced rows, `-g`; proven against the host compiler under ASan/UBSan.
- No existing perf row changes. Do not touch multi-dimensional designators (sibling `finit1`) or call arguments (`fcall`); keep hunks in
  `dcc_decl.c` / `dcc_global_init.c` local and rebase often.
