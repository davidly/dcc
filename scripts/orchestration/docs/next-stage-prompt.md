# Next stage: delete the late-binding machinery (S3p6c, S3p8, S4, S5)

You are the orchestrator for the next stage of the AST-binding plan (davidly/dcc). Read, in this order:
1. `.github/skills/dcc-orchestration/SKILL.md` (tools, setup, rules) and `scripts/orchestration/docs/orchestrator-prompt.md` (your role, integration and stop conditions).
2. `$DCC_ORCH_HOME/progress.md` (default `~/dcc-plan/progress.md`): the cross-session log. Read its last "CURRENT STATE / WHERE TO RESUME" entry first: it names the next action, open bugs and accepted exceptions. If `$DCC_ORCH_HOME` does not exist, run `scripts/orchestration/state-sync.sh restore` first (it rebuilds the state from `scripts/orchestration/state/`); if the file is still missing, start one.
3. Plan `scripts/orchestration/docs/ast-binding-plan.md`: §0.2 (hard constraints), §0.4 (gates), §1, §2.1-2.4 (the inventory), §S3a-c, §S4a-g, §S5a-d, §5.1, §5.4 (dead-code ledger). Do not read the rest.
4. Run `git status -sb`, `git log -10 --format='%h %s'`, `git worktree list`, `git branch --list 'bind/*'`, `python3 scripts/orchestration/hosts-status.py`.

## Where the series stands
- Landed: S1, S2, S3p1-S3p7 (identity producers, the identifier flip, kview infrastructure). AST-builder coverage is roughly half of what the plan targets.
- **The deletion phase starts here.** Still present: `hidden_sym`, `hides_enum`, `ast_block_decl_*`, bind overlay lookups (S3p6c); `deferred_types`, the MIR repairs M1-M11, `ast_block_decls` / `DeclBinding` (S3p8); then S4a-g (MIR stops repairing), S5a-d (pure gate, probes deleted, `find_sym` replaced by `n->sym`), optional S6, S7 (promote gap repros), S8 (remove scaffolding, docs, final gates).
- The deletion payoff depends on MIR consuming AST-bound Syms instead of name lookups for block locals. The identifier flip alone made almost nothing deletable. Treat every deletion as something to be earned by evidence.
- Open bugs, accepted exceptions and non-blocking review items are listed in `progress.md`. None of them is in scope unless a deletion needs one fixed.

## Standing constraints
- No regression of any unit test, corpus result or `tests/perf_baselines.csv` row (cycles and COM size, peep and nopeep); never edit a baseline to accept one. A re-record happens only as an explicit user decision, documented.
- A deletion must be proved dead by evidence, never by reading: a counter at 0 over the corpus and every fuzz window, then `rgsplit.py` shows no output change, then the code goes in the same commit. Never keep a repair "just in case" and never add a new one.
- Dead-code count stays at 103 or lower (`deadcode.sh`); the hunt review is mandatory before landing.
- Models: workers `claude-sonnet-5.5` at high, xhigh for a hard or stuck batch; reviews on the default model; never `mai-code-2`. Never test against older compiler releases.
- Offload all long independent work (fuzz windows, census, corpus sweeps, sanitizer, oracle) across every idle host in `hosts.conf` (local, mint, bee) through `fuzzsplit.py`, `rgsplit.py`, `oraclesplit.py`, `sansplit.py` and `gate-auto.py`; check `hosts-status.py` first and tell workers to report BLOCKED if a host's ssh fails.
- Never build or test in the main tree; never stage `.vscode/settings.json` or `.github/copilot/`; push only with `integrate.py --push --watch-ci`; heavy work only through the splitters.

## Phase 0: census (first, one worker, no deletions)
Goal: a table of which repairs and guesses still fire, so the deletion order rests on data.
1. Bring `main` up to date (pull upstream, build the integration worktree), then create a worker with a brief in `$DCC_ORCH_HOME/briefs/s4p0.md` from `docs/worker-template.md` (type `refactor`).
2. The worker adds `bind_stat` counters (`DCC_BIND_STATS`) at every remaining repair or guess named in plan §2.1-2.4 that lacks one, with no output change (`rgsplit.py` identical), then runs the census over the corpus and the BLK1, BLK2, FLT, FRONT windows with `fuzzsplit.py <built wt> <task> CENSUS` (see `scripts/bind-stats.py --help` for `--fuzz` and `--configs`), in every config (`default`, `stackcheck`, `nonarrow`).
3. Deliverable: `reports/s4p0.md` with, per key: the plan id (A*, M*, P*, D*), applications, apps firing, the shapes (files) that still reach it, and a verdict DEAD (0 everywhere), BUILD-FIXABLE (a bounded set of shapes the build could bind) or STRUCTURAL (needs MIR to consume bound Syms). Hunt-review it only for counter placement (a counter that cannot fire proves nothing).
4. Decide the deletion order from the table: DEAD keys first (a sub-batch each, smallest first, in the order the plan gives: S4a first, then S4b-g one at a time because they edit the `mir_resolve_deferred_metadata` region), then the BUILD-FIXABLE ones as build-side fixes followed by their deletion. STRUCTURAL ones become one design batch: run a `rubber-duck` design review of "MIR consumes AST-bound Syms for block locals" (S3p6c / S3p8) before dispatching it.

## Each sub-batch (method, from S4)
1. Replace the repair body by a counter; the count must be 0 on the census (otherwise fix the build side, never the repair).
2. Delete the code, the functions, statics, macros, fields and tests/fixtures that become unused, and update Doxygen `@par Boundary` headers and module maps. `deadcode.sh` diff against the parent must show nothing newly orphaned.
3. Prove: `prove.py <wt> <parent-wt> <task> --type refactor --deadcode` (gate full, rgsplit identical in all modes and with `DCC_BIND_AUDIT=1`, fuzz windows against the parent tallies, perf rows, dead code, verify-batch).
4. Hunt review (`docs/reviewer-template.md`), fix BLOCKING items, land with `verify-batch.py land`, push with `integrate.py --push --watch-ci` after each wave of at most three merges.
5. Append to `progress.md`: commit subject, evidence, counters now removed, lines deleted, open issues.

## Stop and ask the user
- Any existing perf row would change, or the census shows a repair firing on a shape the build cannot bind without a design change.
- A hunt review is BLOCKING twice on the same item.
- A deletion needs a change outside the stated scope, or upstream changes invalidate the census (re-run it).
- After Phase 0 (report the table and the proposed order), after S4a-g and after S5a-d, pause and report; continue only if the user has not asked to stop.

## Report
A table of landed sub-batches (commit subject, lines deleted, counters removed, gate and fuzz results), what remains of §2.1-2.4, the updated coverage estimate, the exceptions still open, and the proposed next batch. Measure the coverage estimate with `ast-coverage.py` (baseline tree built at the pre-AST commit versus the current integration tree, same corpus) and cite its repair-event, compile-touched and repair-free percentages.
