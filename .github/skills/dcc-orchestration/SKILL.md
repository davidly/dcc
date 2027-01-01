---
name: dcc-orchestration
description: "Work on dcc's move to full AST-builder coverage: carry out a milestone that removes late name and type repairs, measure coverage with the census, prove, review, land, push and follow CI, write the prompt for the next session, and run the multi-host tools in scripts/orchestration (gates, fuzzing, comparison with the parent and with clang, sanitizers, compile-time checks). Use when a task mentions AST coverage, repair-free compiles, M6/D/M2/A1 counters, ast-binding-plan, execute-*.md prompts, landing a dcc batch, or heavy test work spread over several machines."
---

# dcc: AST coverage milestones and orchestration tools

## Start here

- **Carrying out a milestone** (a prompt `execute-*.md`, or "raise AST coverage"): read
  [references/milestone-workflow.md](references/milestone-workflow.md) completely and follow it. Read it again whenever
  your context has been summarized. The prompt gives the goal, baseline and steps. Where a prompt or the user
  differs from this skill, the prompt or the user wins.
- **Writing the prompt for the next session**: the last section of that file.
- **"What is the coverage now?"**: the newest `reports/ast-coverage-*/ast-coverage.md` in the state directory. The number
  is the share of repair-free compiles.
- **One check or a sweep on several machines**: the tool table below.

Tools and prompts live in `scripts/orchestration/` (call it `<tools>`); read its `README.md` for every tool's
options. They are Linux-only and local: CI does not run their self-tests (its unittest step lists `scripts.tests` modules
explicitly), so keep new orchestration tests inside `scripts/orchestration/`, outside `scripts/tests/`, and run them by hand
with `--selftest`. Never run heavy work (gates, fuzz, corpus sweeps) as a local-only loop: use a splitter. All of them use every idle
host at once. If no splitter answers the question, build one on `splitlib.py` instead of a throwaway script. The splitters
refuse a tree whose local binaries are older than its sources: build it again first.

## Setup

- State directory `$DCC_ORCH_HOME` (default `~/dcc-plan`, outside the repo): `hosts.conf`, learned
  `hosts.stats.json` / `hosts.rgcost.json` / `gate-times.json`, `reports/`, `probe/`, `gaps/`, `briefs/`, `progress.md`.
- `hosts.conf`: copy `<tools>/hosts.conf.example` into the state directory and add remote hosts (ssh alias with key
  auth; each needs `ntvcm`, python3, a C compiler, git, rsync). Without it only `local` is used. After adding a host,
  `fuzzsplit.py <built repo> cal BLK1 FLT --hosts <name> --calibrate`.
- Durable state is mirrored in `<tools>/state/`: `state-sync.sh save` at the end of every session (then commit `state/` from
  a worktree), `state-sync.sh restore` on a new machine (refuses a non-empty state directory unless `--force`), then edit
  `hosts.conf` (its ssh targets are placeholders). Names Windows cannot check out are stored with a trailing underscore
  (`com1.sh` -> `com1_.sh`) and restored; `save` fails on any other invalid path.
- Optional: `DCC_MAIN_TREE` (main working tree; default the first `git worktree list` entry), `DCC_ORCH_WT` (parent of
  the integration worktree; default `~/dcc-wt`).
- Check `python3 <tools>/hosts-status.py` before heavy work; `--clean` removes stale scratch dirs (orchestrator only).

## Which tool answers which question

| Question | Tool |
| --- | --- |
| Does the standard gate pass (build, unit, diagnostics, known-bugs, perf rows, runall)? | `gate-auto.py <wt> <task> fast\|full [focus]` (picks the best free host) |
| Do the fuzz windows (BLK1, BLK2, FLT, FRONT) or the bind-stats census pass? | `fuzzsplit.py <built wt> <task> WINDOW...` (CENSUS shards `scripts/bind-stats.py`) |
| Is the output (.mac, stdout, stderr, rc) identical to the parent over `tests/` and extra corpora? | `rgsplit.py <cur> <parent> <task> [--extra DIR] [--modes ...] [--env N=V] [--leak-check]` |
| Is the output correct versus clang (ASan/UBSan) wherever the parent was? | `oraclesplit.py <cur> <parent> <task> --extra DIR` |
| Does the compiler itself run clean under ASan/UBSan on a corpus? | `sansplit.py <cur> <task> --extra DIR` |
| Where does the optimized code (after dccpeep) differ, and is it longer? | `peepsplit.py <cur> <parent> <task> [--extra DIR] [--peep-only]` |
| Which performance rows rise or fall? Write the lowered and new ones. | `perfsplit.py <cur> <parent> <task> [--apply]` |
| Did compile time regress (needs one idle remote host)? | `timesplit.py <cur> <parent> <task> --extra DIR\|--tests` |
| Whole proof for a batch in one command? | `prove.py <wt> <parent-wt> <task> --type fix\|refactor [--deadcode] [--resume]` |
| Is a batch fit to merge? | `verify-batch.py check <wt> --base main --deadcode`; `land` fast-forwards |
| Is `main` fit to push, and push it? | `integrate.py [--push --watch-ci]` (fetch, detached build, prepush, fast-forward only) |
| Which functions or macros became dead? | `deadcode.sh <wt> [out]`; the limit is 2, a ceiling that only goes down |
| What share of late-binding repair work has the AST build displaced (coverage report)? | `ast-coverage.py LABEL=<baseline wt> LABEL=<wt> ...` (same-corpus census per tree; report in `<state>/reports/ast-coverage/`) |
| One program versus clang? | `REPO=<wt> chk.sh <file8.3.c> peep\|nopeep` (leaves a `w-*` dir to delete) |
| Near-valid variants, or a minimal reproducer? | `mutate.py`, `ddmin.py` |

## Rules that always apply

- Work in a git worktree per batch (`git worktree add <wtroot>/<batch> -b bind/<batch> main`); never build or test in the
  main tree. Never stage `.vscode/settings.json` or `.github/copilot/`.
- Existing unit-test and corpus results must never regress. A number in `tests/perf_baselines.csv` never goes up without
  the user's decision; when a test improves, its row is lowered in the same commit. Never test bugs against older
  compiler releases.
- Whenever you read emitted Z80 code, in a review or a bug fix too, look for faster or smaller sequences and carry them out.
  Prove each one safe (registers, flags, control flow), measure it over the suite, commit it on its own and lower the rows it
  improves. Correct code comes first.
- Probe files need 8.3 names and live outside the repo. Never use `--no-probe`.
- Long commands: run them detached with a log file (`systemd-run --user --unit=NAME`) and read the last lines. A gate on a
  busy fleet may queue behind the heavy lock.
- Push only via `integrate.py --push`; never force-push or rewrite pushed history. A commit carries the trailer of the
  agent that makes it.
- You may start subagents, several at once, without asking: for the adversarial review, which every code change needs before
  it lands, and for subtasks that do not depend on each other. Give each one its own scope and scratch folder; none writes in
  a worktree while a check runs there. Check what they find yourself. Only a prompt or a user that forbids them changes this.
- Subagent models: Opus 5.6 at medium effort for reviews and most tasks, Sonnet 5.6 for simple ones.

## Older prompts (`<tools>/docs/`)

They were written for parallel workers in Copilot. Where they differ from the milestone workflow (models, commit trailer,
performance rows, one session doing the work), the workflow wins.

- `orchestrator-prompt.md`: the parallel orchestrator role (dispatch, integrate, records).
- `worker-template.md`, `reviewer-template.md`: briefs with `{{...}}` fields (`{{TOOLS}}`, `{{STATE}}`, `{{MAIN}}`,
  `{{WT}}`, ...) that the orchestrator fills.
- `single-session-prompt.md`: one agent, one checkout, no parallel workers.
- `ast-binding-plan.md`: the plan (sections S1-S8, B-batches, probe matrix).
- `next-stage-prompt.md`: the prompt for the current stage (deletion phase).
