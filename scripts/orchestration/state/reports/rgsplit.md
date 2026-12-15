# rgsplit.py: the RG check split over all hosts

## Built (all in ~/dcc-plan/bin, repo untouched, fuzzsplit.py unmodified)
- `rgsplit.py <cur> <parent> <task> [--modes ...] [--hosts a,b] [--jobs h=N] [--dry-run] [--no-probe]`. Imports fuzzsplit.py
  with importlib (Host.sh, acquire/probe_host claim + heavy lock, load_hosts, load_stats, weights_for, STATS, LOCK).
  Remote: both trees rsynced (`git ls-files` + rsync) to `~/dcc-sync-orch-rg-<task>/{cur,parent}`, built one after the
  other with all jobs, `rg-run.sh` rsynced next to them, run under `nohup flock /tmp/dcc-heavy.lock`, polled over ssh, logs to
  `<cur>/build/rgsplit/`, scratch removed when every host finished rc=0 (kept on host errors). Local uses both ./dcc in place.
- `rg-run.sh <cur-repo> <parent-dcc> <cur-dcc> <outdir> <listfile> <jobs> <modes...>`: rg.sh compare logic and DIFF output, explicit list
  and jobs. Differences from rg.sh: ONE pool over all (file, mode) tasks (a file's modes adjacent), the parent and current compile of a
  task run concurrently, and a `TIME <ms> <file> <mode>` line per task. rg.sh is untouched.
- Weights: window `RG` in hosts.stats.json = tasks per second per job (1 / mean task time, EMA 0.5, stragglers excluded),
  falling back to weights_for's other-window ratios, then hosts.conf.
- Stragglers: `tests/tcapblk.c -gline` takes ~66 s per compiler on its own and no split can shorten it. Files with a task >= 15 s are remembered in
  `hosts.rgcost.json` (cost relative to the host's mean task) and placed first on the host that finishes them soonest; the remaining files go
  by weight (bigger sources first, so each host gets a mix). A stale entry is dropped when the file runs fast again.

## Validation
1. `--dry-run`, three hosts: `local 383 files (39%) mint 276 (28%) bee 321 (33%)` (configured/other-window weights), later with measured RG weights ~33/33/34.
2. Split correctness, parent base7318, cur integration, mode gline: local-only `rg.sh` (72 s) gave 96 DIFF lines; `rgsplit.py` across all
   three hosts (several runs, also after each algorithm change) gave the identical sorted DIFF set (`diff` empty, 96 lines) each time.
3. No-difference, all five modes, 980 files x 5 modes: exit 0 `RG PASS`. Same-commit trees (integration vs a private `rgtest` worktree at 4ffce6ee):
   3 hosts: 91 s (local 86 s, mint 11 s, bee 14 s; the local time is the tcapblk -gline straggler); 2 hosts (local busy with another worker's job): mint+bee 107 s.
   Local-only `rg.sh` for a comparable 5-mode job (before the pooling, s2b vs s2a, which I should not have used): 163 s.
   Without the straggler the hosts finish in 11-17 s each, i.e. the floor is the straggler, not the split.
4. Stats after the runs (RG tasks/s/job): local 8.1-9.5, mint 5.0-5.4, bee 5.3-5.5 (mint/bee ~0.55-0.68 of local); shares ~37% / 31% / 33%.

## Limitations
- Wall time is bounded by the slowest single task (tcapblk -gline ~66 s even with parent and current compiled in parallel).
- First run with a new pair of trees has no straggler knowledge (the straggler may land on a slow host once); hosts.rgcost.json is shared by all trees.
- rg.sh includes both compilers' headers from `<cur>` (`-I.`), as before.
- Incident: two of my early validation runs used the live worktrees s2a/s2b (my mistake, per the orchestrator's note); my logs there were deleted afterwards.
- Cleanup: rgtest worktree removed, my scratch dirs on mint/bee removed, scratch files and logs deleted. `dcc-sync-orch-rg-S2a` leftovers belong to the other worker.
