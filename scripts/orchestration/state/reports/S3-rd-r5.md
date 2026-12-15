# rd-r5 verdict on `reports/S3-design-r5.md` (A* position-keyed pre-pass): NO-GO as written

Rubber-duck 149281c6, source + existing reports only (no new probes).

## BLOCKING

1. **Position identity is not yet sound.**
   - `dcc_preproc.c:1182` splices macro expansions into mutable source, shifting later offsets. `tok_start_pos` is an
     expanded-buffer offset, not a macro-definition position. Includes are spliced into that buffer. `__func__` becomes a string node.
   - `dcc_ast_capture.c:450` and `dcc_mir.c:2027` build inline clones without copying source positions.
   - Per-function declaration ids are freed at `dcc_ast_bind_audit.c:226`.
   - Fix: stabilise an expansion-aware token sequence before recording ranges; function-qualified declaration identities; retain callee
     bindings; explicitly remap callee params/locals to caller temporaries. Prove replay and macro-paste identity before adopting lookup by position.
2. **Visibility boundaries underspecified.**
   - `int d = sizeof(d)`: visible after the complete declarator, before the initializer. An array bound inside the declarator may still
     name an outer `d`. `dcc_ast_build.c:3037` skips initializers and retains barriers, so the current binder is not a complete oracle.
   - Fix: specify and test declarator, enumerator, for-init and K&R parameter boundaries; ordinary identifiers, tags, members and labels
     are distinct namespaces.
3. **The narrowing ordering rule cannot reproduce today's decisions alone.**
   - Later declarations are lexically skipped, so their uses resolve to an outer symbol or default to `int` (`dcc_func.c:2508`,
     `dcc_ast_build.c:190`). Initialised later declarations abort the old analysis. The speculative parse deliberately leaves `g_decl`
     partly clobbered for `register int i, j` (`dcc_func.c:2590`). Dependencies also use `has_init` (`dcc_array_narrow.c:1048`).
   - Fix: shadow the ENTIRE old decision and its state effects, not only earlier/later types. Separate any intentional semantic change.
4. **Deleting scan 2 is not byte-neutral as proposed.**
   - `probe/D-r5/res300.txt` shows 3 changed files. The frame comparison checks total bytes, not each offset or all state.
   - Suppressed scans can still allocate labels (`dcc_expr.c:1091`, `dcc_diag_emit.c:590`). The duplicate scan dates from initial commit
     `b85d1433`; the rationale is unrecorded.
   - Fix: preserve exact label allocation. Compare frame offsets, flags, diagnostics, raw MAC, COM and debug metadata before deleting.
     Label-only changes normally keep machine code if references stay consistent, but this has not been shown for these outputs.

## NON-BLOCKING

- Pre-pass neutrality needs explicit state accounting. Suppressed errors still bump `g_diag_error_count` (`dcc_diag_emit.c:497`); the
  binder rolls back separately. The identifier census runs before the scans; `process_compound()` resets binding records
  (`dcc_stmt.c:44`). Snapshot and restore these, plus tables, counters and diagnostic ordering. Equal scan counts do not prove equal compile time.
- Lower-risk partial route: make scan 1 the eventual producer (narrowing delayed, frame sizing kept) and first converge the existing bound
  real/initializer path. Targeting the for-counter scratch arena reaches the largest measured guess category but does not complete inline
  or scan binding. Rank by risk: incremental convergence lowest, scan-1 producer medium, A* highest. None is proven fully neutral yet.

## Suggested first two batches / order

1. Identity and scope proof: expansion-aware token/replay ids, clone lifetime/remapping, declarator-boundary shadows. No consumer flips.
2. Transactional producer shadow: reuse scan-1 infrastructure; compare complete narrowing decisions, offsets and state with diagnostics
   suppressed and restored.

Keep both scans until exact neutrality is proven. Resolve the memo's contradictory S3p5 ordering, split S3p6 into shadow and flip, and defer
guess deletion until every arena (including initializer and inline clones) is covered.
