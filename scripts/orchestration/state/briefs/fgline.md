# Brief: fgline (BUG-112: `-gline` compile time is super-quadratic in the number of block scopes)

Read `~/dcc-plan/briefs/F-common.md` first (and through it `~/dcc-plan/worker-template.md`), then this brief.

- Batch: **fgline**. Type: fix batch (output-neutral: a performance fix of the compiler itself). Worktree `/home/dave/dcc-wt/fgline`,
  branch `bind/fgline`, base `main` `aa047ccb`.
- Focus apps: `tcapblk tblkshd tblkhide tc99ctl tc89decl`. Fuzz windows: `BLK1 FRONT`. Reserved test names: none needed (see Tests).
  Bug numbers if you must park something: BUG-155..159.

## The bug (read `~/dcc-plan/gaps/bug112.md`; generator `~/dcc-plan/probe/bug112/gen.sh <blk|szf|for> <N>`)

`dcc -gline` on a function with many block scopes costs about N^2.5 (shape `{ int v = s; s = v + 1; }`: N=250 2.6 s, N=500 12.4 s,
N=1000 72.6 s; plain 0.76 s, `-g` 0.54 s). `tests/tcapblk.c -gline` takes ~64 s per compile (plain 2.0 s) and is the straggler of every
RG run. Only `-gline` is affected. Not yet investigated: suspects are the per-scope debug names (`_Z%04d` assembler-name ordinals,
`dcc_asmname.c` ~344) with a linear lookup per scope, line-table/scope-record emission re-walking all earlier scopes, or a quadratic
list/array append. Profile first (`perf`/`gprof`/`valgrind --tool=callgrind` on the N=500 `blk` program, or plain `gdb` sampling) and
fix the actual hot spot; do not guess.

## Acceptance

- Raw `.MAC` byte-identical to the parent snapshot for every corpus program in ALL five RG modes (`rgsplit.py`; this is a pure speed
  fix: ANY diff is a failure, including `_Z####` names and `-gline` line tables). Also compare `gen.sh` shapes N=250/500/1000 old vs new.
- Scaling becomes roughly linear to n log n: report the same N table before/after; `tests/tcapblk.c -gline` should drop from ~64 s to a
  few seconds (report the number) and the other `gen.sh` shapes likewise. Plain and `-g` timing must not get worse.
- Other `-gline` super-linear spots at larger N (many labels, many statics, many locals in one block, many for statements, many functions):
  measure with 2-3 more generated shapes; fix what you find if the fix is local, otherwise record it in the report.

## Tests
A wall-clock test is flaky; add a deterministic guard instead where possible (for example an existing-style unit/host test or a counter
that asserts the algorithmic work is linear), or make the RG straggler list shrink (`~/dcc-plan/hosts.rgcost.json` remembers it: do NOT
edit that file, tell the orchestrator to). If you add a test, keep it small, and keep `tcapblk` itself in the corpus (it is its test).
No new perf rows are needed unless you add a runnable `tests/*.c` program.
