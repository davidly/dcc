# rd-t1: rubber-duck review of T1 Phase 0 (verbatim summary of the reviewer's message)

Verdict: **NO-GO** for P1-P6 as a forecast of the final architecture. The current flip is useful for targeted diagnosis, not complete-flip conclusions.

## Blocking

- **Scan and build disagree.** Two frame scans precede the bound build (dcc_func.c:3708); narrowing also reparses forward while skipping declarations (dcc_func.c:2548). Simply enabling the existing binder is insufficient. A build-produced token table arrives too late without a pre-pass.
- **p4's cause is misidentified.** Both existing p4 COMs reproduce the report: parent exits 0; flip exits 1. Assembly comparison shows the flip propagating the shift into `DE` instead of truncating to 16 bits. dcc_mir.c:13374 exempts only *deferred* shifts from widening by the count. The flip's final MIR has `binary ... type=4 off2=4`; the correct q1 twin has `type=34 off2=34`. The symbol swap and later repair make this a **hybrid-sensitive M6 defect**, not proven an `ast_ident_symbol` defect. Fix shift-width/count handling and test it separately.
- **The interception is not a complete flip.** dcc_ast_build.c:125 retains `hidden_sym`; the swap restores only `sym`, while AST helpers called during MIR lowering still use intercepted lookup. Initializer capture calls `mir_lower_expr` directly (dcc_mir.c:7610); current initializer nodes are unflipped, so this is not proof of a present escape, but "single MIR entry" is false. Replace pointer interception with explicit node/record identity and audit all capture and clone paths.
- **A view is not necessarily the C type.** dcc_declarator.c:424 changes narrowed `int` storage to `unsigned char` before filling the view. Preserve the declared semantic type separately from the optimized storage type.

## Non-blocking

- The 9% / 22-24% figures are **read-event fractions**, not distinct identifiers; existing counters cannot establish the distinct fraction. Deduplicate by function and expansion-aware token identity. Arena registration broadly matches the named scratch arenas, but `norec_init` also includes discarded/speculative expressions, and `norec_none` is a fallback, not exclusively enumerators.
- Zero instrumented guess hits do not prove all guesses are gone: deferred-type setters and MIR repairs lack per-ident attribution. `peek_type` has no substantive reader; `A7.peek_differs` rises from 9,160 to 9,355 (census-compare.txt).
- Flip-off RG and 310/89 flip-on counts are supported by the logs, excluding the version line. The extern probe's +128 B is real but does not establish an intrinsic checked-baseline regression. Prototype-array equality is not established by `audit_symbol`; audit it explicitly. Test `-g`/`-gline` locations, audit mode, lifetime across functions and compile time; the scratch node grows about 216 -> 240 bytes on this host.

## Batch order recommended by the reviewer

1. **Shift repair, neutral:** exclude all shifts from count-driven M6 widening; ensure late-known long counts are narrowed. Prove main RG/diagnostic identity, then test p4/q1 in scratch and both execution modes.
2. **Binding infrastructure, neutral:** pre-bind stable declaration/token identities and semantic types before scans; shadow-check scan/build agreement without changing decisions.
3. **Arena convergence, neutral first:** bind scan, narrowing, inline and initializer paths; handle skipped declarations, scope and record lifetime. Then change their consumers together, with frame-layout checks.
4. **Residue identity, neutral:** complete barrier, initializer, long-name and collision families; replace uncovered direct readers.
5. **Family flips, output-changing:** rerun P1-P6 on coherent families; schedule measured MIR compensations before each flip. Keep baseline rows unchanged.
6. **Deletion, neutral:** remove guesses and M1-M11 only after per-family tripwires and residue coverage reach zero.
