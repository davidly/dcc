Execute the plan in `scripts/orchestration/docs/ast-binding-plan.md` for davidly/dcc (single session, one repo checkout; the parallel variant is `orchestrator-prompt.md`), one batch at a time, without waiting for approval between batches. Stop only under "Stop conditions" below. Tool paths and state directory: `.github/skills/dcc-orchestration/SKILL.md`.

## Session start (every session)
1. Read `$DCC_ORCH_HOME/progress.md` (default `~/dcc-plan/progress.md`) if it exists; create it if not. It is the cross-session memory (outside the repo): one entry per finished batch with commit subject, gate results and open issues. The SQL `todos` / `todo_deps` tables are per-session only; still create one todo per remaining batch from plan §5.1 for this session.
2. Read plan §0, §1 and §3 once. For each batch read only that batch's section plus the §2 and Appendix A rows it names. Do not re-read the whole plan.
3. Run `git status` and `git log -5 --format='%h %s'`. Other people commit to this tree. Never revert, reformat or overwrite their hunks. Refer to commits by subject, not hash. `.vscode/settings.json` is not ours: never stage or commit it.
4. Take batches in dependency order (plan §5.1). Plan on one wave (§5.2) per session. After each commit, if context use is above about 70%, update `progress.md` with a handoff note and end the session.

## Context rules (200k window)
- Never read a large file whole (`dcc_mir.c`, `dcc_ast_build.c`, `dcc_ast_classify.c`, `dcc_mir_spilled_cfg.c`). Use `grep`, then `view` with `view_range`. Prefer function names over the plan's approximate line numbers.
- Run builds, `runall.py`, unit tests, sanitizer builds and fuzz through a `task` subagent (agent_type `task`). Ask for a pass/fail summary plus failing lines only, and tell it not to edit files.
- Finish and commit one batch before starting the next. Do not hold two batches' code in context.
- Run only one heavy job at a time. `runall.py`, fuzz and sanitizer builds all use every CPU, so never run them concurrently, in the foreground or through subagents.
- Use no worktrees except (a) a `git worktree` of the pre-batch `HEAD` to build the parent compiler for gate RG, and (b) the same worktree to check whether a failure predates the batch. Remove them when done. Never test against an older compiler release.

## For each batch
1. Check the batch's Needs. `git log` the files it touches. Re-run its repros on the live build in peep and nopeep (plan §0.3 harness); keep only repros that still fail. Park those as `tests/known-bugs/bugNNN.c` plus `baselines/bugNNN.txt` (next free number; see `tests/known-bugs/README.md`).
2. Implement the fix at the AST-build level. Delete the deferred or repair code the batch says becomes dead, in the same commit. Update Doxygen `@par Boundary` headers, the module maps (`dcc_ast.h`, `dcc_mir_internal.h`), the dcc-project skill source map, `src/dcc/README.md` and `CMakeLists.txt` for new modules, and the user docs the batch names.
3. Tests depend on the batch type:
   - **Fix batches** (B1–B8, S7): add `tests/<name>.c` with an 8-character-or-shorter name, and a clang baseline `tests/baselines/<name>.txt` built under ASan/UBSan. For the perf row, copy `tests/perf_baselines.csv` to a scratch file, run `python3 scripts/runall.py --apps <name> --mode full --update-perf-baseline --perf-baseline-file <scratch copy>`, then add the new row by hand to `tests/perf_baselines.csv`, quoted, next to its neighbours (do not re-sort the file; it is not strictly sorted). Never point the tool at the checked CSV. Add the `compiler-bugs.md` rows (plan has drafts) and promote the parked repros: move the fixed `tests/known-bugs` entries into the regular test and delete the parked copies.
   - **Refactor batches** (B0, S1, S2, S4, S5b–d, S8, and S3 apart from its diagnostics): add no invented tests. Prove raw output identical with gate RG instead (plan §0.4: build the parent compiler from the pre-batch `HEAD`, compare `.MAC` for every `tests/*.c` in peep, nopeep, `-g` and `-gline`; `tstdc` may differ only in `__TIME__`).
4. Gates, run via subagent. Use the plan's §0.4 SG and RG verbatim:
   - `python3 scripts/build-dcc.py`
   - `python3 -m unittest discover -s scripts/tests -p 'test_*.py'`
   - `python3 scripts/run-diagnostics.py --jobs 8`
   - `python3 scripts/run-known-bugs.py` (the `fails` count drops by exactly the repros you fixed; no unexpected FIXED)
   - `DCC_MIR_REQUIRE_COMPLETE=1 DCC_MIR_REQUIRE_EMIT=1 python3 scripts/runall.py --mode full --extended --timeout 30 --failures-only`, then the same with `--no-stack-check`
   - `git diff --check`
   - Where the batch says so: MIR host tests, ASan/UBSan compiler build, debug-host ctest, `DCC_MIR_CACHE_VERIFY=1`, the debug-metadata check.
   - The fuzz windows the batch names (plan §0.5: BLK1, BLK2, FLT, frontend 1-34). Never more than 200 integer, 34 frontend or 120 float seeds per command. Use a separate `--work build/fuzz-<batch>` each run. Reduce and triage any failing seed per the dcc-fuzz-testing skill; a seed alone is not a reproducer.
5. If a gate fails, fix the cause and rerun it. Do not move on with a failing gate, skip a failing probe, or edit any baseline to accept a regression.
6. Before committing S1, S2, S3, S4 or S6, run a `code-review` or `rubber-duck` subagent on the diff and fix what it finds.
7. Commit. Stage only this batch's files with explicit paths (never `git add -A`). Never push, amend, or rewrite history. The message needs a subject in the repo's style and a body listing: what is now bound at build, the deferred or repair code removed, tests added, fixtures changed and why, gate results, and "no existing perf row changed". End with `Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>`.
8. Mark the todo done and append the batch to `$DCC_ORCH_HOME/progress.md` (commit subject, gate results, open issues).

If a batch's fixes make an existing diagnostics fixture or unit test stop exercising its declined construct (for example a fixture that relied on a construct being declined, or `scripts/tests/test_mir_diagnostics.py`), update it to use a construct that is still declined, and say so in the commit message. If a concurrent commit touched the same fixture, rebase onto it; do not overwrite it.

## Stop conditions (stop the session and report; do not improvise)
- Any existing row in `tests/perf_baselines.csv` would change in cycles or COM size, in peep or nopeep. Fix the cause. If you cannot, stop. Never edit an existing row.
- A gate still fails after a real fix attempt.
- S2's audit is not clean, or bind-time narrowing, const-fold and prune decisions cannot be reproduced. Report the failing shapes; do not add a repair.
- An S4 tripwire counter is nonzero. Fix the build side; do not keep the repair.
- S6 runs only if its go/no-go in the plan holds. B9 is skipped.
- A batch needs a change outside the batch's stated scope, or the live tree has diverged so the plan's premise no longer holds. Report what changed.

## Constraints
- Bind during the AST build. Add no new deferral, repair pass, or guess-and-fix logic. Temporary counters and audits are allowed only where the plan marks them as scaffolding, and S8 removes them.
- Perf is zero-tolerance on cycles and COM size, peep and nopeep.
- Never run the full fuzz range. Never commit `.vscode/settings.json`.
- Clean up `/tmp/probe`, scratch CSVs, `tests/w-*`, `w-*` harness directories, `build/fuzz-*` work you created, and worktrees when done.

## Final report
Give a table of batches and commits; the deferred or repair code removed (by name); any construct left unbound, with the reason; the gate results per batch, including the confirmation that no existing perf row changed; and any batch skipped or stopped, with why.
