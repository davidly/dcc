# TOOL1b report

Files to promote from `/home/dave/dcc-plan/bin-next/` to `bin/`:
`timesplit.py`, `mutate.py`, `ddmin.py`, `prove.py`, `prove-parent-tallies.json`, `integrate.py`, `README.tools` (5 paragraphs appended).
Nothing else in `bin-next/` differs from `bin/`. All tools are stdlib-only Python 3 with `--selftest` (timesplit, mutate, ddmin, prove, integrate: all `ok`).
Proof outputs: `/home/dave/dcc-plan/probe/TOOL1b/`.

## timesplit.py
`python3 timesplit.py <cur> <parent> <task> (--extra DIR ... | --tests) [--rounds 5] [--limit 3.0] [--modes "plain: g:-g gline:-gline"] [--allow-local]`
Claims one idle remote host (claim + `/tmp/dcc-heavy.lock`), rsyncs and builds both trees there, times parent/cur interleaved best-of-N, reports median/p90/max/total ratio, files > 1.5x. Refuses hosts with load/core > 0.5 before; checks other-process load after (TIME INVALID, exit 2). TSV: `<cur>/build/timesplit/<task>.tsv`.
Proofs (all passed):
- same sha, `tool1c` vs `tool1` (30 files, mint, 5 rounds): median 1.003, p90 1.015, max 1.024, total 0.999, `TIME PASS`.
- older `tool1b` vs `tool1c`, 3 rounds: median 1.004, max 1.031, total 1.007, `TIME PASS`.
- slow wrapper (`probe/TOOL1b/slowtree`, dcc sleeps 0.15 s): max 7.8-8.2x, total ~9.5x, `TIME FAIL`, exit 1.
- claim released and `~/dcc-sync-orch-ts-*` removed after each run.
Limits: the heavy lock is held from build to the end of timing, the claim for the whole run; local only with `--allow-local`.

## mutate.py / ddmin.py
`python3 mutate.py <seed.c|dir> --out DIR [--count N] [--seed S] [--ops ...] [--valid-only]`: deterministic (rerun identical), `mNNNNNN.c`, `manifest.tsv`.
Proof: 200 mutants of `tternarg.c` + `tlongaud.c`: token-delete 31, token-dup 39, stmt-dup 34, ident-swap 27, paren-del 37, const-change 32; clang-valid 82/200 (41%). `--valid-only --count 40`: 40/40 valid.

`python3 ddmin.py <in.c> --pred 'CMD {}' [--out r.c] [--jobs 4] [--valid-cmd 'CMD {}'] [--simplify]`.
Proofs: synthetic `grep -q needle {}` on a 300-line file: 8169 -> 13 bytes (1 line), 23 predicate runs. Real bug `gaps/S3p5ax282-constfold.c`, predicate = `chk.sh` (REPO=tool1c) exit 1 (clang/dcc differ), `--valid-cmd` = -Werror classes + UBSan + same output under `-ftrivial-auto-var-init=zero|pattern`: 819 -> 438 bytes, 2152 predicate runs, ~30 s (`gp/red282.c`). SIGTERM kills the process groups and removes the temp dir; selftest checks no strays.
Limits: cannot delete a function together with its call sites (reduction stops at 438 bytes); weak validity gates reduce to undefined-behaviour reproducers, so always give a strong `--valid-cmd`; predicates that run programs need their own `timeout`.

## prove.py
`python3 prove.py <wt> <parent> <task> --type fix|refactor [--focus a,b] [--fuzz BLK1,BLK2,FLT,FRONT] [--env-runs 'N=V;..'] [--extra DIR] [--deadcode] [--resume] [--dry-run] [--keep-going]`.
Steps pre, gate, rg, rg-eN, rg-x, fuzz, perf, deadcode, verify, each a call of the existing tool; fails fast; `build/prove/<task>.json`, `reports/<task>-proof.md`, final `PROOF PASS|FAIL`, DONE fragment. Parent tallies in `prove-parent-tallies.json`.
Proofs:
- `--dry-run` prints the plan.
- Dirty tree: `PROOF FAIL ... steps=0/5`, later steps SKIP.
- Real run (`tool1c` scratch commit 6e5a6e3b vs `tool1`, `--type refactor --focus tnarwin1 --env-runs DCC_BIND_AUDIT=1 --extra probe/TOOL1b/c30 --fuzz FRONT`): `PROOF PASS tp1 head=6e5a6e3b steps=8/8`, fragment `full-gate=PASS@6e5a6e3b fuzz=FRONT:ok34 perf-rows-changed=0` (output `prove-A.out`).
- `--resume` of the same task: all steps "resumed", instant PASS (`prove-B.out`).
- Parent `tool1b` (older): rg `8 DIFF` -> `PROOF FAIL tp1c steps=2/6`, exit 1 (`prove-C.out`).
Limits: only FRONT was run (BLK1/BLK2/FLT need long windows; tallies come from the table). The tool needs `gate-auto.py`/`deadcode.sh` from `bin/` (looked up in `bin-next` first, then `bin`).

## integrate.py
`python3 integrate.py [--wt W] [--target sha] [--push] [--skip-prepush] [--watch-ci] [--main-tree P --remote R --branch B --build-cmd C --prepush-cmd C --gh G]`.
Exit 0 READY/PUSHED, 1 verification/CI failed, 2 usage, 3 refused. Prepush accepted only if failed steps == `host-baselines` and the failing app is only `tvastruc` (text seen in the retained prepush logs: `Failed: host-baselines`, `FAIL  tvastruc  1.12s`).
Proofs (never pushed to the real origin):
- real dry run with `--wt tool1c --skip-prepush`: `INTEGRATE READY dfc5696d...` (origin 0 ahead; would push 1 commit) (`integrate-skip.out`).
- with real prepush (`--wt tool1c`, no `--push`): `PREPUSH ACCEPTED` (only host-baselines/tvastruc failed), `INTEGRATE READY dfc5696d...` (`integrate-prepush3.out`, 468 s). Two earlier attempts correctly returned `PREPUSH FAIL` / `build failed` because gcc hit `Disk quota exceeded` writing to the full `/tmp` tmpfs (other agents' `/tmp/cr-*` dirs); the passing run used `TMPDIR=<dir under probe/>`. Set TMPDIR off `/tmp` when `/tmp` is nearly full.
- fake remote (throwaway bare clone under `probe/TOOL1b/fake`): origin-ahead refusal, diverged ("not a descendant") refusal, dirty-wt refusal, `--push --skip-prepush` refusal, real push to the bare repo (fast-forward), plus selftest scenarios: push refused when the verified sha differs from local main, fake `gh` watch with one rerun of a cancelled run.
Limits: `--watch-ci` is only tested with a fake `gh`; the real gh CLI output fields (`databaseId,headSha`) follow the task text. The tool never merges. The worktree `--wt` is left detached at the target.
