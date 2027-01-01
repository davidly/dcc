Orchestration tools. They are for local use on Linux (bash, ssh, rsync, GNU find). CI does not run their self-tests: the
workflow's unittest step names `scripts.tests` modules explicitly and `runall.py` covers `tests/`, so nothing discovers
this folder; run `python3 <tool> --selftest` by hand. Every splitter
reuses fuzzsplit.py's host machinery: it probes and claims the idle
hosts of hosts.conf (local, mint, bee), splits the files by host speed, rsyncs and builds the trees under
~/dcc-sync-orch-<kind>-<task>/, runs the share under /tmp/dcc-heavy.lock, collects, and removes the scratch directory when
all hosts finished rc=0. `local` is always a candidate; --hosts is only for small smoke runs. Details: each module docstring
(`python3 <tool> --help`, `--selftest` for the unit tests).

Setup. The tools live in the repository; machine-local state does not. State directory: $DCC_ORCH_HOME (default
~/dcc-plan). It holds hosts.conf (copy hosts.conf.example; without it the tools run on `local` only), the learned
hosts.stats.json / hosts.rgcost.json / gate-times.json, and the reports/, probe/, briefs/ and progress.md that the prompts in
docs/ refer to. Other variables: DCC_MAIN_TREE (the repository's main working tree; default the first `git worktree list`
entry), DCC_ORCH_WT (parent of the integration worktree used by integrate.py; default ~/dcc-wt), DCC_HEAVY_LOCK (gate-auto.py).
The durable part of that state (progress log, briefs, reports, gap repros, calibration, hosts.conf, small probe sources) is
kept in `state/` so it survives a machine rebuild: `state-sync.sh save` copies the state directory into `state/` (commit
it at the end of every session), `state-sync.sh restore` copies it back to `$DCC_ORCH_HOME` on a new machine (it refuses
a non-empty directory unless `--force`); then edit hosts.conf, whose ssh targets are placeholders. `state/` is also checked
out on Windows, so `save` stores a file or directory named like a Windows device (`com1.sh`, `nul.txt`) with a trailing
underscore on the name (`com1_.sh`), `restore` undoes that, and `save` fails on any other path Windows cannot create.
Usage: `.github/skills/dcc-orchestration/SKILL.md`; the AST-binding process itself: docs/.

gate-auto.py   python3 gate-auto.py <repo> <task> <fast|full> [focus-apps] [--host NAME]
  Question: run the standard gate once, on the best free host. Picks a host by heavy-lock/claim state, idle CPU and recent
  gate time, runs gate.sh (local) or remote-gate.sh (rsync + build + tests there). Exit status is the gate's; history line
  `<sha> <tier> PASS|FAIL clean|DIRTY` goes to <repo>/build/gate/history.txt. gate.sh stages: build, unit-par.sh, diagnostics,
  known-bugs, diff --check, perf-rows; `full` adds strict runall (stack-check and --no-stack-check).

fuzzsplit.py   python3 fuzzsplit.py <repo> <task> BLK1|BLK2|FLT|FRONT|CENSUS... [--hosts a,b] [--env NAME=VALUE] [--calibrate]
  Question: do the clang-oracle fuzz windows (fuzz.sh) pass, split over all hosts? CENSUS shards scripts/bind-stats.py and
  merges the result. Details in the docstring.

deadcode.sh   deadcode.sh <repo> [out-file]
  Question: which functions, statics and macros in src/dcc are now unused? Diff base vs batch to find newly orphaned code
  (the plan's limit is 2).

ast-coverage.py   python3 ast-coverage.py [--out DIR] [--reuse] [--fuzzsplit-args '--hosts local'] LABEL=WORKTREE LABEL=WORKTREE ...
  Question: how much of the late-binding repair work has the AST build displaced, compared with a baseline? The first
  LABEL=WORKTREE is the baseline (a built tree at the commit to compare against); the others are compared with it. Runs the
  CENSUS window (fuzzsplit.py, every idle host) on each tree, then writes `<state>/reports/ast-coverage/ast-coverage.md`
  and `.json`: repair events and compiles touched against the baseline, per-family and per-group tables, repair-free
  compiles (no repair fired at all), key movement and the largest repairs still applied. Only the compiles every tree
  produced are measured, so a baseline that cannot compile a newer test drops that test from every tree. `--reuse`
  re-renders from saved `raw-<label>.json`; `--selftest` checks the arithmetic.
  Baseline tree recipe (corpus identical to the current tree's):
    git worktree add --detach <base> <commit> && cd <base> && rm -rf tests &&
    git checkout <current-commit> -- tests scripts/clang-oracle-fuzz.py scripts/clang_oracle_gen.py scripts/clang_oracle_float_gen.py &&
    cp -a <current-wt>/tests/extended-tests/. tests/extended-tests/ && git add -A tests scripts &&
    python3 scripts/build-dcc.py --skip-debug-host --jobs 4
  (`git add -A` keeps the synced file list equal to the files on disk; remove the worktree when the report is done.)

rgsplit.py   python3 rgsplit.py <cur> <parent> <task> [--extra DIR] [--no-tests] [--modes "plain: c:-c audit:@DCC_BIND_AUDIT=1"] [--leak-check] [--stats]
  Question: is the current compiler's output (.mac, stdout, stderr, rc) identical to the parent's, for the tests corpus
  and any --extra corpus, in every mode? Success line `RG PASS ... identical`; otherwise `DIFF <file> <mode> <mac|out|err|rc>`.
  `tag:opts@N=V,N=V` gives one mode environment variables for both compilers; `c:-c` compares the module output;
  --leak-check prints `LEAK <file> <mode>` when the current .mac has more `#d<digit>` internal-name leaks than the parent's
  (fails the run); --stats adds per-mode `STATS` lines (rc distribution, .mac line totals, largest changes) for expected-diff
  batches. Use it instead of a private rg.sh loop for every "no unintended codegen change" proof.

oraclesplit.py   python3 oraclesplit.py <cur> <parent> <task> --extra DIR [--tests] [--modes default,nonarrow,nopeep] [--keep-same-wrong gaps/]
  Question: does the current compiler produce CORRECT programs (output equal to host clang with ASan/UBSan) wherever the parent
  did? Per (file, mode) and tree it classifies OK/WRONG/CE/TO, per pair OK, FIX, SAME-WRONG (pre-existing, non-blocking),
  DIFF-WRONG, REGRESSION (blocking), plus MODEDIV (default vs -fno-narrow disagree). Prints `ORACLE PASS|FAIL`, writes
  <cur>/build/oraclesplit/<task>.tsv; --keep-same-wrong copies the pre-existing-bug sources as <task>x<nn>-<name>.c. Use it for
  any miscompile fix or optimiser change in place of ad-hoc chk.sh loops; programs need a printing main and fixed-width types.

sansplit.py   python3 sansplit.py <cur> <task> --extra DIR [--tests] [--modes "plain: g:-g gline:-gline nonarrow:-fno-narrow"]
  Question: does the compiler itself (ASan+UBSan build, detect_leaks=0 unless --leaks) run clean over this corpus in every
  mode? Each host builds its own sanitizer copy; prints `SAN <file> <mode> <first line>` per finding (ASan, `runtime error:`,
  rc>=128, timeout), a de-duplicated `SAN-SITE` table by (function, file:line), then `SAN PASS|FAIL`. rc 1 diagnostics are not
  findings. Use it after frontend/parser/lowering changes that touch memory or integer arithmetic instead of san1.sh scripts.

peepsplit.py   python3 peepsplit.py <cur> <parent> <task> [--extra DIR] [--no-tests] [--peep-only] [--modes ...]
  Question: where does the code after dccpeep differ from the parent's, and is it longer? (rgsplit.py compares dcc alone.)
  Prints `DIFF <file> <mode> <old> -> <new>` in instructions, largest growth first; the diffs are in build/peepsplit/<task>/.
  --peep-only shows only the effect of dccpeep changes. Use it after every change to dccpeep or to code selection.

perfsplit.py   python3 perfsplit.py <cur> <parent> <task> [--apps a,b] [--apply]
  Question: which performance rows does a change raise (UP), lower (down) or add (new)? Runs the full suite in both trees; the
  two runs of a test always share a host, and a test whose parent numbers depend on host or date is marked ENV. --apply writes
  the lowered and new rows to tests/perf_baselines.csv, never a higher number.

  Both spread the corpus over every idle host at once and learn the speed of each host from a full run (`PEEP` and `PERF` in
  hosts.stats.json). Write a new check the same way, on splitlib.py (`run_workers`, `split_files` or `split_by_cost`, `learn`),
  not as a script for one machine.

verify-batch.py   python3 verify-batch.py check <worktree> [--deadcode] | land <worktree> --verdict clean|non-blocking
  Question: is a batch branch fit to merge (clean tree, descends from main, gate history has `full PASS clean` for HEAD, no
  perf-baseline row removed or raised, no .vscode/.github/copilot files, dead-code limit) and, with `land`, fast-forward it. Use it as
  the last step before merging any batch instead of checking those items by hand.

hosts-status.py   python3 hosts-status.py [--clean] [--top]
  Question: which hosts are idle or claimed, and are stale ~/dcc-sync-orch-* scratch dirs left behind by failed runs?
  --clean removes only stale, unused ones on unclaimed remote hosts. Use it before queuing heavy work and after a failed run.

timesplit.py   python3 timesplit.py <cur-repo> <parent-repo> <task> (--extra DIR [--extra DIR2] | --tests) [--rounds 5] [--limit 3.0] [--modes "plain: g:-g gline:-gline"] [--allow-local]
  Question: did compile time regress, free of load noise? Claims ONE idle remote host exclusively (and /tmp/dcc-heavy.lock) for the
  whole run, builds both trees there, times parent and cur interleaved best-of-N per file and mode, and reports the median, p90,
  max (with file), total ratio and the files above 1.5x. TIME PASS = max ratio <= --limit and total <= 1.15; TIME FAIL exits 1;
  TIME INVALID (exit 2) when the host was loaded by others. Files with parent time < 20 ms count in totals only.
  Results: <cur-repo>/build/timesplit/<task>.tsv. Use it after optimizer/lowering changes instead of ad-hoc timing on a busy host.

mutate.py   python3 mutate.py <seed.c|dir> --out DIR [--count 200] [--seed S] [--ops token-delete,token-dup,stmt-dup,ident-swap,paren-del,const-change] [--valid-only]
  Question: give me many near-valid C variants of real programs. Deterministic (same seed -> same files) mutants m000001.c ...
  with OUT/manifest.tsv (origin, op); default keeps all, --valid-only keeps those clang -fsyntax-only -std=gnu99 accepts.
  Feed the directory to rgsplit/oraclesplit (--extra) to compare diagnostics or code between trees.

ddmin.py   python3 ddmin.py <input.c> --pred 'CMD with {}' [--out reduced.c] [--jobs 4] [--valid-cmd 'CMD with {}'] [--simplify]
  Question: reduce a compiler-bug reproducer. Delta debugging by lines, then tokens (--simplify: also constants/idents); the
  predicate exits 0 while the bug shows ({} = candidate file, 8.3 name, private temp dir, timeout -k 2 60 each); --valid-cmd
  is a second gate so candidates stay well-defined C (use clang -Werror + UBSan + same output under different auto-var-init;
  weak gates reduce to undefined behaviour). Prints final size and predicate-run count. It cannot remove a function together
  with its call sites; do that by hand if needed.

perf_rows.py   python3 perf_rows.py <repo> <base> [--head]
  Question: may the changes to tests/perf_baselines.csv land? Rows may go down or be appended. gate.sh, remote-gate.sh, prove.py
  and verify-batch.py use it.

prove.py   python3 prove.py <worktree> <parent-worktree> <task> --type fix|refactor [--focus a,b] [--fuzz BLK1,BLK2,FLT,FRONT] [--env-runs 'DCC_BIND_AUDIT=1'] [--extra DIR] [--deadcode] [--resume] [--dry-run]
  Question: run the worker's whole proof pipeline in one command. pre (clean tree, main ancestor, ./dcc built from HEAD) ->
  gate-auto full -> rgsplit (+ env runs, + extra dir, --leak-check) -> fuzzsplit windows vs parent tallies -> perf rows
  (perf_rows.py) -> deadcode (<=2) -> verify-batch check, one heavy step at a time, each step a call of the existing tool.
  Records <worktree>/build/prove/<task>.json, writes reports/<task>-proof.md, prints `PROOF PASS|FAIL <task> head=<sha>
  steps=n/m` and a DONE fragment. --type refactor fails on any rg DIFF, fix only lists them. --resume skips PASSed steps of the same HEAD.

integrate.py   python3 integrate.py [--wt ~/dcc-wt/integration] [--target sha] [--push] [--skip-prepush] [--watch-ci]
  Question: is main fit to push, and push it. Fetches origin (git -C main fetch), reports upstream commits, REFUSES (exit 3,
  never merges) when local main is behind or diverged from origin/main, checks the target out detached in the integration
  worktree, builds, runs prepush.py --keep-going --parallel 4 (only the known host-baselines/tvastruc failure is accepted).
  Without --push it is a dry run ending `INTEGRATE READY <sha>`. --push (refused with --skip-prepush) pushes fast-forward only
  to origin main; --watch-ci follows the Actions run for that sha and re-runs a cancelled job once. Test hooks: --main-tree,
  --remote, --build-cmd, --prepush-cmd, --gh; `--selftest` uses throwaway repos.

Support files: splitlib.py (shared host plugin layer of oraclesplit/sansplit/peepsplit/perfsplit), dcc-fixture.sh (fake sanitizer compiler for
the sansplit self test), fuzzsplit.py (host machinery), rg-run.sh (rgsplit per-host worker), chk.sh (single-file oracle).
