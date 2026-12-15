VERDICT: NON-BLOCKING ONLY

Second hunt review of `bind/s3p4` head `356a66e0` (reviewer `cr-s3p4`, saved by the orchestrator because the review agent is read-only).

## Old blockers: fixed
- `probe/S3p4/cr/lnsib.c`, `lgb1.c`, `lng/ln02..06`, `lng2/ln02..04` match clang; `7da981dd` fails to build them.
- A caller with 128 or more distinct identifiers and no collision gives the same MAC as the base.
- Collisions past the 128-name table are bound correctly (`cost/k002`, `k002b`, `k003` with 4300 names, `k003b`).
- tinlcap5 is wrong on `7da981dd`, tinlcap6 fails to build there; both pass on head.

## What was compared
| Check | Corpus | Result |
|---|---|---|
| RG head vs base (plain, -g, -gline, stack-check, -fno-narrow, DCC_BIND_AUDIT, S3P4 verify+abort, --leak-check) | 6057 files x 6 modes | S3p1/cr, S3p3a/cr, cr2 identical; tests/ differs only in tinlcap1..6; rest generated capture programs; 0 LEAK |
| RG head vs `7da981dd`, same modes | 8176 files x 6 modes | only g2 (over-fire fix), lng, lng2, tinlcap5/6 differ |
| MIR verify env vs plain | 44 files | return codes identical to base |
| Oracle (clang vs dcc, head vs base) | g1-g7, cost/ | 0 REGRESSION, 0 MODEDIV |
| Oracle, forced-bind tree | full test suite + alias-hazard programs | all pass |
| ASan/UBSan compiler build | tests + 7 corpora x 3 modes | only 2 known parent sites: `expected_arg_type` >16 params, `ts3p1_m032` |
| `#G` / `#global` / `#d` leak scan | 121 g7 files, tinlcap1..6 x 4 modes | none |
| Hazards hz01, hz02, hz06 | callee static local, later/tentative globals, block extern, callee param/local named like the global, A->B->C chains, static-global load reuse | head correct in all modes; base wrong on hz01/hz02 |
| 1500 globals (large `#G` index) | k005 | correct |

Oracle DIFF-WRONG files on g1 (p120, p239, p433, p565, p608, p612, p623, p738) are wrong on both trees; head's wrong output lines are a subset of base's.

## Non-blocking findings
1. **Residual BUG-211.** `sizeof(global[i])` and `sizeof(tab)/sizeof(tab[0])` in an inline callee still measure a same-named caller array: the `AST_INDEX` branch of the `AST_SIZEOF_EXPR` lowering in `dcc_mir.c` (~4728) copies `root->name`, not the `#G<n>` name. Parent is also wrong; the BUG-211 row's "sizeof of a global" claim is only partly true. Repro `gaps/S3p4x264-sizeof-index-capture.c`. (Doc wording to fix in the rebase, or fix the branch.)
2. **Compile cost.** Real inline tests 0.98-1.01x base CPU. Synthetic collision-heavy files 1.4x (k002) to 1.8x (k004, 0.41 s -> 0.75 s); output 22% larger because correct code is now emitted; `7da981dd` costs the same. `timesplit` not run (no idle host); local best-of-7 CPU times.
3. **pz2.** A same-named local in a sibling block makes the global load bound where the base was not; the bound load is not narrowed. Output correct, slightly larger.
4. **Identifiers > 63 chars.** Both trees reject `hz05.c` with "undeclared identifier"; unrelated.

## New parent bugs (independent of S3p4)
`gaps/S3p4x265-nestedblock-ptrarray-typing.c`, `gaps/S3p4x266-forinit-global-type.c`, `gaps/S3p4x267-inline-ptrparam-after-blocklocal-arg.c`.

## Not run
`timesplit` (no idle host), a large local fuzz campaign, a debugger-host run.
Artefacts: `probe/S3p4/cr2/`. Reviewer's `~/dcc-sync-orch-rg-S3p4cr2m` dirs on mint and bee need a later `hosts-status.py --clean`.
