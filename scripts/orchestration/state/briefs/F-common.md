# Common brief for the BUG-fix workers (F-decl, F-gline, F-init1, F-init2, F-call)

User directive (17:19): "fix BUG-110, BUG-111 and BUG-112 and any other that have been identified as part of the drive for 100%
AST builder coverage ... using subagents". This SUPERSEDES the standing "unrelated bugs are captured, not fixed" rule for the bugs
named in your own brief only. Rule 9 of `~/dcc-plan/worker-template.md` still applies to anything else you find.

Read `~/dcc-plan/worker-template.md` first and follow it (rules 1-10, report format, tooling: `gate-auto.py`, `fuzzsplit.py`,
`rgsplit.py` incl. `--env`, Isolation rule), with these differences for a FIX batch:

- Worktree `/home/dave/dcc-wt/<batch>` on branch `bind/<batch>` (created for you from `main` at `aa047ccb`). `main` can move while you
  work (other fix workers merge serially): `git rebase main` before your final gate and again if `git log --oneline HEAD..main` is
  non-empty at the end. Textual conflicts in a file you share with a sibling worker are yours to resolve; re-run the gate after.
- Parent snapshot for RG: `git -C /home/dave/dcc-wt/<batch> worktree add --detach /home/dave/dcc-wt/<batch>-base main`, built with
  `python3 scripts/build-dcc.py --skip-debug-host --jobs 8` (rebuild/re-add it after every rebase onto a moved main so RG attributes
  every difference to your change). Remove it when done. `python3 ~/dcc-plan/bin/rgsplit.py <wt> <wt>-base <batch>` is the RG check.
- Siblings running now (never touch their worktrees or branches): `s2c1` (the AST-binding decision gate: `dcc_ast_build.c`,
  `dcc_declarator.c` BIND branch, `dcc_func.c`), `fdecl` (BUG-110/111: `dcc_func.c` SpecParseState, `dcc_declarator.c`), `fgline`
  (BUG-112: `-gline` scope/debug emission), `finit1` (BUG-107/108/109: multi-dimensional designators and 2-D struct arrays,
  `dcc_decl.c`, `dcc_global_init.c`), `finit2` (BUG-104/105: string-initializer length diagnostic, local struct 2-D char member,
  `dcc_decl.c`, `dcc_global_init.c`), `fcall` (BUG-106: call argument that is a row of a 2-D array member, `dcc_ast_*`).
- For each bug: promote its reproducer from `tests/known-bugs/bugNNN.c` (+ `baselines/bugNNN.txt`) to a regular test: `git mv` to
  `tests/<tname>.c` and `tests/baselines/<tname>.txt` (names reserved in your brief; fix the header comment so it describes a regression
  test, not an open bug), add its perf row to `tests/perf_baselines.csv` (APPEND only; generate on a scratch copy as the template says),
  and close the entry in `compiler-bugs.md` exactly as the precedent commit does: `git show 97908364 --stat` and
  `git show 97908364 -- compiler-bugs.md` (remove the `## BUG-NNN` section and its summary-table row, add one row to the "Found ..."
  regression table with the test link). A DIAGNOSTIC reproducer (expects an error) instead goes to
  `tests/diagnostics/fixtures/` or `tests/diagnostics/` with its host baseline and a matrix entry per `tests/known-bugs/README.md` and
  `scripts/run-known-bugs.py` docstring. Read `tests/README.md` and `tests/known-bugs/README.md` for the rest (oracle generator etc.).
  BUG-110/111/112 have no `compiler-bugs.md` entry: add only the "Found ..." table row (use the BUG number in the text).
- Add a few more regression cases around the fixed construct (neighbouring forms, local AND file scope, -g where it matters) in the
  same test file; prove every expected output with the host compiler (`chk.sh` does it under ASan/UBSan).
- Output policy: RG against your parent snapshot must show NO difference except programs your fix is meant to change; list each
  changed file and why. **No existing row of `tests/perf_baselines.csv` may regress** (cycles or COM size, peep or nopeep). An existing
  row may change ONLY if the fix intentionally changes that program's output AND the new cycles and COM size are <= the old in both
  peep modes; report old/new for each such row and update only those rows. Anything else: fix the cause or report BLOCKED.
- Gates: `gate-auto.py <wt> <batch> full <focus>` once at the end (and `fast` while iterating); fuzz windows named in your brief via
  `fuzzsplit.py` (all idle hosts); RG via `rgsplit.py`. Heavy jobs queue per host; siblings use the same hosts, waiting is normal.
- Never push, never open GitHub issues, never stage `.vscode/settings.json`, never edit `~/GitHub/dcc`. One commit on your branch,
  subject in repo style ending `(<batch>)`, with the Co-authored-by trailer from the template. Dead code your fix orphans goes in the
  same commit (`~/dcc-plan/bin/deadcode.sh <wt> /tmp/dead-<batch>.txt`: count must stay <= 103).
- Final message <= 150 words, first line `DONE|BLOCKED|HANDOFF <batch> branch=bind/<batch> head=<sha> full-gate=PASS@<sha>|FAIL
  fuzz=<tallies> perf-rows-changed=<n existing rows changed, listed in the report>`. Report to `~/dcc-plan/reports/<batch>.md`.
- If a bug turns out to need the AST-binding series' infrastructure (a structural change beyond a local fix), stop and report BLOCKED
  with what you found; do not build a repair or a second code path.
