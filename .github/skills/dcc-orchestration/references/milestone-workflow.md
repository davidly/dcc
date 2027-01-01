# Carrying out an AST coverage milestone

One session takes one milestone from the state of `main` to a pushed, green commit. Paths: `<state>` is the state directory
(`~/dcc-plan`), `<wt>` the worktree of the milestone, `<parent>` a detached worktree of the commit it starts from, `TASK` a
short name you choose, `<scratch>` your scratch folder. All worktrees and scratch live under `~/dcc-wt`. Tools are in
`scripts/orchestration` unless a path is given.

## Background

- dcc compiles C for the Z80 and CP/M, with 16-bit `int` and pointers. A peephole optimizer, dccpeep, runs after it.
  Programs run in the emulator ntvcm.
- A function body is parsed into an AST with bound names and lowered to instructions (MIR, `src/dcc/dcc_mir.c`). Then
  code is selected. Many functions are matched whole by shape ("kernels"), which depends on instruction names, types, order
  and `bound_name`.
- Older code lowered expressions before names and types were known and repaired the MIR afterwards. The migration removes
  these repairs, so that names and types are decided once. Each repair counts its uses under a key such as
  `M6.binary_types`.
- The census compiles a fixed corpus and reports the events per key. A compile without any repair is "repair-free"; the share
  of these is the coverage. The pair `M1.alias_*` is bookkeeping and is not counted.
- The plan is `<state>/ast-binding-plan.md` (published copy: `scripts/orchestration/docs/`). Its repair tables name the site
  of each key.
- With `DCC_BIND_AUDIT=1` some programs stop with `type bound=33 live=2` or the reverse, on `main` too. Their code is right.

## Start

1. Read the prompt, the last CURRENT STATE entry of `<state>/progress.md` with everything after it, and the last report.
2. Check with gh that the last CI run on `main` passed. A real failure is fixed first.
3. Check free memory, `/dev/shm`, disk, and that the remote machines answer.
4. Create `<wt>` on a new branch and `<parent>` detached, both at `main`, and `<scratch>`. Build both.
5. Look at the dead-code count (limit 2). A function you stop using must be deleted in the same landing.

## Order of the work

1. **Find the causes before changing code.** Print every change the repair makes over the corpus, group the changes by cause,
   and write a table: events, compiles, and how many compiles become repair-free when that cause alone is cleared. Work in
   the order of the last number.
2. **Move each decision to where the instruction is made**, one commit per cause, with one function per rule and no
   copies. The output of every existing test stays the same. List the functions that lose their kernel before each main change.
3. **Delete the repair and its counter** only with an argument that nothing can reach it. A zero count is not enough. Never add
   a repair, and never move, rename or narrow a counter to make a number fall.
4. **Then improve the Z80 code** of the operations you touched, each improvement in a commit of its own.

Wrong-code fixes go first, each in its own commit.

## Principles

- **dcc before dccpeep.** Fix wrong code in dcc at the stage where it goes wrong, and never hide it with a dccpeep rule. If a
  change makes code slower or larger, restore the good code in dcc. Change dccpeep only if the fault is its own or if dcc
  cannot see what is needed, and say why. Every program must be right with dccpeep off.
- **Concise code.** Delete more than you add. Prefer one general rule to special cases, and no kernel for a single function.
  Report the lines added and removed under `src`.
- **Dead code** goes. The limit is a ceiling that stops growth, not a target: old dead code may be removed too, in commits of
  its own. Look at what a host test checks before you delete a helper that only tests call: keep a useful test by moving the
  helper into the test code. Then lower the limit to what is left (`prove.py`, `verify-batch.py`, their README and this skill).
  It never goes up.
- **Better Z80 code.** If a known type or constant allows a shorter or faster sequence, such as a byte operation, no
  needless extension or a cheaper comparison, dcc should emit it. Give cycles and bytes before and after. No test may get
  slower or larger.
- **Performance rows** only go down: each of the four numbers at or below the old one, and at least one lower. Lower the rows
  a commit improves, in that commit, and list them in the report. If a correct fix needs a higher number, leave it on a
  local branch with the proof that the old number came from wrong code, and ask.
- **Compile time.** Follow AGENTS.md. A lookup by name inside a loop over bindings once made 1000 blocks twice as slow, and
  only `check-compile-scaling.py` showed it. Run that script before you start a review.
- **Bugs you find** are in scope if they are small: fix each in its own commit. Record the others with a reproducer
  (`tests/known-bugs/bugNNN.c`, a section and a table row in `compiler-bugs.md`, a baseline from
  `scripts/run-known-bugs.py --update`). A fix that serves one spelling often breaks another. If its cause is a limit of
  the type representation, record it.

## Machines

`<state>/hosts.conf` lists them: `local` and the remote hosts `mint` (the user calls it dgmint) and `bee` (ssh name `dgbee`).
Run independent checks on different machines at the same time, and compare times only between runs on the same machine.

| Machine | Good for |
| --- | --- |
| local (ARM64, 16 cores, fastest) | builds, test suite, gate, proof, prepush |
| bee (x64, 24 cores, about half the speed per core) | sanitizers, large batches of programs, gdb |
| mint (x64, 24 cores, a little slower than bee) | batches, compile-time checks while nothing else runs there, gdb |

- `prove.py`, `sansplit.py` and `fuzzsplit.py` share out the work themselves; `--hosts` picks machines. For your own batches
  copy the source tree with rsync to `~/dcc-sync-orch-probe-TASK`, build it there, and split the programs. Never touch
  `~/GitHub/dcc` on a remote host. If a host is down, use the others and say so in the report.
- gdb cannot run programs on the local machine. Use it on bee or mint to find where the compiler itself crashes, loops or
  decides wrongly. Build a copy there with `CFLAGS="-std=c11 -w -O0 -g"` and
  `python3 scripts/build-dcc.py --skip-debug-host --no-static --jobs 20`, then
  `gdb -batch -ex run -ex bt --args ./dcc -I. FILE.c -o OUT.mac`.
- Fuzz at most 300 programs per machine per run.

### Keep the machine alive

- `/tmp` and `/dev/shm` are memory. A stopped test run leaves up to 2 GB in `/dev/shm/dcc-runall`, and a full one makes tests
  fail with "write failed". Look there after you stop anything, and delete your own runs.
- A miscompiled program can print without end. In your own scripts always limit output (`head -c 20000`, `ulimit -f`), time
  (`timeout 10`) and memory (`systemd-run --user --scope -p MemoryMax=8G`).
  Sanitized host programs need `ASAN_OPTIONS=hard_rss_limit_mb=1024` too, because `ulimit -v` breaks them. One such
  program, made by a line reducer without a limit, took 16 GB and brought the editor down. Give this rule to reviewers.
- Start long checks with `systemd-run --user --unit=NAME` and a log file, so that they survive a crash of the editor.
- Stopping `prove.py` leaves its fuzz jobs running on the remote hosts. Stop only your own, in `~/dcc-sync-orch-fz-TASK`.

## Testing

Run these from the worktree.

- Build: `python3 scripts/build-dcc.py --skip-debug-host --jobs 12`, without warnings.
- One program against clang: `REPO=<wt> timeout 50 sh scripts/orchestration/chk.sh FILE.c peep|nopeep </dev/null`. The base name
  has at most 8 characters. Use copies in scratch, because it leaves `w-*` folders beside the source.
- Suite: `python3 scripts/runall.py --mode full --timeout 30`, with `--apps a,b` for some tests. Diagnostics:
  `python3 scripts/run-diagnostics.py --jobs 8`. Known bugs: `python3 scripts/run-known-bugs.py`.
- Output against the parent in eight option sets (plain; stack check with float and long printf; `-c`; `-gline`; `-fhexio`;
  `-foctio`; both; neither): `rgsplit.py`, or `python3 <state>/repro-s6/cmp.py <parent> <wt> 4 plain,stack` and the
  same with `c,gline`, `hex,oct` and `both,neither,g`, in parallel. tstdc.c may differ, because it prints the time.
- Random programs: write a generator shaped like the change, and use the older ones in `<state>/repro-s6`. Use `int16_t` and
  `int32_t`, so that the result does not depend on the size of `int`. Build with
  `clang -fsigned-char -fsanitize=address,undefined` to drop undefined programs. What counts is "right on the parent,
  wrong or rejected on the branch".
- Tables beat random programs for declarators and operators. Include the small cases where a wrong size happens to be right,
  such as a row of 2 bytes, the size of a pointer.
- Each bug fixed needs a test that fails on the parent, with clang output as its baseline, and a new performance row. Make
  rows with `runall.py -updatePerfBaseline -perfBaselineFile` on a copy of `tests/perf_baselines.csv`, and copy only the
  rows you mean, quoted.

Never build or test in the main tree. Do not edit or rebuild a worktree while a check runs on it.

## Landing

All checks pass on the same final code commit. If the code changes, they start again.

1. Compile time: `python3 scripts/check-compile-scaling.py` in parent and branch in turn, at least twice each, on a quiet
   machine. It sees steps of 50 ms only; check a doubtful row with user time.
2. Proof: `prove.py <wt> <parent> TASK --type fix --fuzz BLK1,BLK2,FLT,FRONT --env-runs 'DCC_BIND_AUDIT=1'
   --extra <state>/repro-s6/probes --deadcode`. Explain every difference; the full list is in `build/prove/TASK-rg*.log`.
3. Sanitizers: `sansplit.py <wt> TASK --tests --extra <state>/repro-s6/probes --hosts mint,bee`, while the proof runs.
4. Adversarial review by one or more subagents, started as soon as the code is committed, while the proof runs; see below.
   Each verdict must be CLEAN or NON-BLOCKING ONLY.
5. Census: in a new folder under `<state>/reports`, copy `raw-B0.json` from the last census and its `raw-now.json` as
   `raw-OLD.json`. Run `ast-coverage.py --reuse --out DIR B0=<parent> OLD=<parent> now=<wt>` with full paths. Delete an old
   `raw-now.json` before each new run.
6. `python3 scripts/prepush.py` in the worktree.
7. Write the report (`<state>/reports/`) with a before/after table, and a new CURRENT STATE entry in `progress.md`. No
   trailing spaces and no addresses: the folder is published in the repository.
8. `state-sync.sh save`, commit the state, build, and give that commit its own gate:
   `python3 scripts/orchestration/gate-auto.py <wt> TASK full`.
9. In the main tree: fast-forward local `main` to `origin/main`, then run the worktree's
   `verify-batch.py land <wt> --verdict clean|non-blocking --rm <parent>`. It merges and removes both worktrees.
10. If gh shows no CI run in progress: `integrate.py --push`. It runs prepush again. Then follow the CI workflow.

Land each part on its own before the next one starts.

### The review

Give the reviewer the two commits, what is new and where it is risky, the open bugs, what is known and accepted, and the reports
of earlier reviews. It works in worktrees and scratch of its own, changes nothing in the repository, keeps the limits above,
and writes a report with the verdict on the first line, minimal programs, and the output of branch, parent and clang. Ask for new
seeds, for generators of its own, and for programs written by hand: blocking faults have come from those.

For a change with separate risks, start one reviewer for each, in parallel, and tell each what the others cover.

BLOCKING means that the change adds wrong code, the rejection of a valid program, or superlinear compile time. A fault that
the parent has too does not block; it is fixed or recorded.

A fix that accepts more programs has one more duty. If a program that the parent rejects now compiles but gives a wrong value,
the change is BLOCKING, also when the cause is another bug that is already recorded. Turn that case into a clear error message
again, and the change can land. Check that any advice in the message gives the right value.

## Deciding without asking

- Merge and push without asking only if the prompt allows it and every check that can run before a push has passed. If not, do
  not push.
- A review that is BLOCKING twice on the same item: take the item out onto a local branch, record it, and have the rest
  reviewed again.
- Three different attempts at a step without progress: record what you tried and go on.
- Put questions into the report under QUESTIONS and choose the safe option.
- Add a short dated line to `progress.md` after each commit or decision.

## CI

- A push to `main` cancels a running CI run. Wait until it has finished, unless the push fixes it.
- A job cancelled because GitHub had no runner: rerun only that job, up to three times. If macOS still gets none while Ubuntu
  and Windows are green, go on and say that macOS was not tested.
- A real failure: fix it with a new commit that passes the same checks. If you cannot, push a normal revert commit and stop.

## Clean up

Save probes and generators worth keeping to `<state>`. Then remove your worktrees, branches and scratch, the scratch of your
reviewers, your `~/dcc-sync-orch-*TASK*` folders on the remote hosts and your runs in `/dev/shm/dcc-runall`, and nothing
else. Branches with parked work stay.

## Final message

What landed (commits), one before/after table, the bugs fixed and found, what did not land and why, the questions, and the next
milestone with the coverage it would give, calculated from the new census.

## Writing the prompt for the next session

The next session knows nothing of this one. The skill holds what stays the same, so the prompt holds only:

- a first line that says to load this skill and to reread the prompt and the workflow after a summary;
- the goal, and the baseline: final commit, coverage, events and compiles of the counters in question;
- the coverage after each counter is cleared, one after the other, calculated from `raw-now.json`;
- the parts in order, with file, function and line of each site at the current commit, and what is a guess;
- the open bugs that share the cause, and what is not part of the session;
- the next free bug number, the dead-code count, parked branches, and worktrees that must stay;
- anything that differs from the workflow, whether it may push without asking, and when it is done.

Save it as `<state>/execute-NAME.md`.
