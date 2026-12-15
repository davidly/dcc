# Brief: S3p3a (Track S3: anonymous local struct/union identity by position; MAC byte-identical, no table, no consumer)

Read `~/dcc-plan/worker-template.md` (rules 1-10; sibling list and base sha in it are STALE), `reports/S3-design-r5b.md` (Q1 key `(g_src_generation, tok_start_pos)`, Q4 "anon struct" paragraph, `probe/D-r5b/q4.py`, `d5b.patch` = the scratch no-scan-2 patch with anon replay), `reports/S3-rd-r5.md` (reviewer blocking points), `reports/S2e8.md` (barrier spans that contain anonymous/multi-tag shapes).

STANDING RULES: no unit test and no existing perf row (cycles, COM size, peep or nopeep) changes; `tests/perf_baselines.csv` rows are never edited (append only). Dead code goes in the commit that orphans it (deadcode <= 103). Output-changing work is NOT allowed in this batch except the debug-metadata numbering described below, which must be classified file by file.

## Why

Every pass over a function body (scan 1, scan 2, narrowing builds, the real build) re-parses a local `struct { ... } v;` and `add_struct_def` (dcc_types.c ~520) de-duplicates only NAMED local structs by `(g_src_generation, tok_start_pos)`. Anonymous ones get a fresh `__anon_N` entry in `struct_defs`/`field_defs` and a fresh tag index on EVERY pass (`g_anon_struct_counter`, +256 per pass, 26 declarators in the 307-file census). That drift is why deleting scan 2 (S3p3b) needs a replay compensation, why `-g` `;@dcc-field <owner-id>` numbering depends on the number of passes, and why S2e8b cannot bind anonymous-tag declarations. Make anonymous local definitions position-keyed exactly like named ones, so the Nth parse of the same source position returns the same entry.

## Objective

1. Anonymous struct/union definitions inside function bodies (and in block scopes, for-init, nested in other structs, in typedefs inside a function, behind macros/`#include`) are keyed by `(g_src_generation, tok_start_pos)` of the `struct`/`union` keyword or the brace (pick one, document it; it must be unique per definition and identical across passes; reviewer evidence in r5b Q1: the key is sound for a function's own tokens). A repeated parse reuses the existing `struct_defs`/field entries instead of appending, and `g_anon_struct_counter` does not advance for a reused entry.
2. Plain `.MAC` and COM byte-identical on the RG corpus in all 5 modes vs the parent, with `DCC_BIND_AUDIT` unset and `=1`. `-g`/`-gline` `.DBG`/metadata may change ONLY in anonymous struct numbering (`__anon_N` names and owner ids derived from table position); classify every differing file (script it; show the diff is a pure renumbering: a consistent bijection of ids within the file, nothing else). If the debug diffs are not pure renumbering, STOP and report. `dcc-debug-host` fixtures/ctests and any test that pins metadata must pass unchanged; if one pins an owner id, report it (do not edit it silently).
3. Delete what this orphans (e.g. any counter/reset only the per-pass anonymous churn needed). Keep the named-struct path unchanged.

## Phase 0 (MANDATORY: write `reports/S3p3a.md`, then STOP and message `PHASE0 S3p3a` in <= 150 words; a rubber-duck reads it; continue only after GO)

| # | question | needs |
|---|---|---|
| 1 | every site that creates an anonymous struct/union/enum-with-body entry or advances `g_anon_struct_counter`; how `add_struct_def` dedupes named ones today; where a repeated parse appends | code list |
| 2 | census: per file, how many anonymous local definitions are re-created per pass (scan 1, scan 2, narrowing, real) and what refers to them by index after the first pass (tag index in `Type`, `field_defs` owner ids, `-g` output, MIR) | counters/trace |
| 3 | uniqueness of the key: macro-generated definitions (the same macro used twice on one line, `##` paste), definitions in an `#include`d function body, definitions inside an inline-callee that is recorded and cloned, K&R, a definition in a `sizeof`/cast, `__typeof__`-like uses if supported | >= 12 probes (8.3 names) under `probe/S3p3a/`, identical keys across passes, unique per definition |
| 4 | what the existing 16 `-g` diffs of `probe/D-r5b/q4cmp.txt` (`tblfcons` etc.) look like and whether position-keyed reuse makes them go away or become a pure renumbering | scratch run |
| 5 | state: struct scope/depth tables, `nstruct_defs`/`nfield_defs` restore points in `ast_bind_begin/end` and in the narrowing speculative parse; does reuse interact with `spec_parse_save/restore`, block-scope tag lookup (S2c tag scopes) or the S2e8 barrier spans? | code list + probes |
| 6 | hunt shapes: nested anonymous structs, anonymous union in struct, struct arrays of anonymous structs, anonymous struct in for-init, same anonymous layout twice in one function (must stay two types), declaration inside a macro invoked twice, inside inline callees, with `register`/narrowing candidates | probes |

GO/NO-GO: G1 MAC identical on all probes and a scratch run of the full RG; G2 key unique/stable on the probes; G3 debug diffs, if any, are pure renumbering.

## Gates / rules

Worktree `/home/dave/dcc-wt/s3p3a`, branch `bind/s3p3a`, base = `main` (orchestrator tells you the sha in the launch message; `git log` must show `(T2a)` once T2a is merged); parent snapshot `/home/dave/dcc-wt/s3p3a-base` (detached, built with `python3 scripts/build-dcc.py --skip-debug-host --jobs 8`). Gate: `rgsplit.py` (env unset and `--env DCC_BIND_AUDIT=1`; compare `.MAC`, `.DBG`, stdout, stderr, rc), `gate-auto.py ... full` (comma-separated focus), `fuzzsplit.py ... BLK1 BLK2 FLT FRONT` (parent tallies BLK1 160-161 ok + 0-1 INVALID / 39 limit-only, BLK2 171/29, FLT 118/2 INVALID, FRONT 34; re-measure), perf zero-diff, unit tests (`scripts/tests/*`), MIR host tests, debug-host ctest, ASan/UBSan focus. One commit, subject ending `(S3p3a)`, body per template, Co-authored-by trailer. Edit/create tools only; no heredocs, no `sed -i`, no python file writers (orchestrator rule: edit tools only). Never push; never touch `/home/dave/GitHub/dcc` beyond what the launch message allows; never stage `.vscode/settings.json`; one heavy job at a time; every long command under `timeout -k 10`; leave no children; no password use on mint/bee.

STOP/BLOCKED: any `.MAC`/COM byte diff, any perf row change, a debug diff that is not a pure renumbering, a pinned metadata test that would need editing, deadcode > 103. Report `reports/S3p3a.md` and finish with `DONE|BLOCKED|HANDOFF S3p3a branch=bind/s3p3a head=<sha> full-gate=PASS@<sha> fuzz=<tallies> perf-rows-changed=0`.

## Bugs

Unrelated bugs: capture under `~/dcc-plan/gaps/S3p3ax<n>.c` (rule 9). Known and logged, do not touch: BUG-194..211 (BUG-210/211 are the use-before-later-local and inline-clone captures from r5b).
