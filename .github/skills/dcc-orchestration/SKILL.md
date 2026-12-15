---
name: dcc-orchestration
description: Run the multi-host orchestration tools in scripts/orchestration for the dcc AST-binding plan: split gates, fuzz windows, raw-output (rgsplit) and clang-oracle comparisons, sanitizer sweeps, compile-time checks, one-command batch proof, batch verification and guarded push, plus the orchestrator, worker and reviewer prompts. Use when executing, proving, reviewing or integrating AST-binding batches, or when a task needs heavy corpus/fuzz work spread over several machines.
---

# dcc orchestration tools

Tools and prompts live in `scripts/orchestration/` (call it `<tools>`); read its `README.md` for every tool's
options. They are Linux-only and local: CI does not run their self-tests (its unittest step lists `scripts.tests` modules
explicitly), so keep new orchestration tests inside `scripts/orchestration/`, outside `scripts/tests/`, and run them by hand
with `--selftest`. Never run heavy work (gates, fuzz, corpus sweeps) as a local-only loop: use a splitter.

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
| Did compile time regress (needs one idle remote host)? | `timesplit.py <cur> <parent> <task> --extra DIR\|--tests` |
| Whole proof for a batch in one command? | `prove.py <wt> <parent-wt> <task> --type fix\|refactor [--deadcode] [--resume]` |
| Is a batch fit to merge? | `verify-batch.py check <wt> --base main --deadcode`; `land` fast-forwards |
| Is `main` fit to push, and push it? | `integrate.py [--push --watch-ci]` (fetch, detached build, prepush, fast-forward only) |
| Which functions or macros became dead? | `deadcode.sh <wt> [out]`; the limit is 103 |
| What share of late-binding repair work has the AST build displaced (coverage report)? | `ast-coverage.py LABEL=<baseline wt> LABEL=<wt> ...` (same-corpus census per tree; report in `<state>/reports/ast-coverage/`) |
| One program versus clang? | `REPO=<wt> chk.sh <file8.3.c> peep\|nopeep` (leaves a `w-*` dir to delete) |
| Near-valid variants, or a minimal reproducer? | `mutate.py`, `ddmin.py` |

## Rules that always apply

- Work in a git worktree per batch (`git worktree add <wtroot>/<batch> -b bind/<batch> main`); never build or test in the
  main tree. Never stage `.vscode/settings.json` or `.github/copilot/`.
- Existing unit-test, corpus and `tests/perf_baselines.csv` results must never regress; a baseline re-record is an
  explicit user decision. Never test bugs against older compiler releases.
- Probe files need 8.3 names and live outside the repo (`$DCC_ORCH_HOME/probe/<task>/`). Never pass `--hosts` outside
  smoke runs; never use `--no-probe`.
- Long commands: run async and read the last lines; a gate on a busy fleet may queue behind the heavy lock.
- Push only via `integrate.py --push --watch-ci`; never force-push or rewrite pushed history. Commits carry the
  `Co-authored-by: Copilot <223556219+Copilot@users.noreply.github.com>` trailer.
- Subagent models: workers `claude-sonnet-5.5` at high (xhigh if needed), reviews on the default model; never
  `mai-code-2`.

## Prompts (`<tools>/docs/`)

- `orchestrator-prompt.md`: the parallel orchestrator role (dispatch, integrate, records). Start here.
- `worker-template.md`, `reviewer-template.md`: briefs with `{{...}}` fields (`{{TOOLS}}`, `{{STATE}}`, `{{MAIN}}`,
  `{{WT}}`, ...) that the orchestrator fills.
- `single-session-prompt.md`: one agent, one checkout, no parallel workers.
- `ast-binding-plan.md`: the plan (sections S1-S8, B-batches, probe matrix).
- `next-stage-prompt.md`: the prompt for the current stage (deletion phase).
