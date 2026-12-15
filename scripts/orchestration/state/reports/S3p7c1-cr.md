# S3p7c1 hunt review (cr-s3p7c1b, head af0fc0ea; the same diff is now 9642a17a after a message-only amend)

Orchestrator disposition: **BLOCKING by the template rule, WAIVED as NON-BLOCKING by the orchestrator** (see the end). First reviewer `cr-s3p7c1` was wiped by an IDE crash; this is the resumed review. Artefacts `probe/S3p7c1/cr/` (`notes.md`, `rep/`, `gaps/`, `rgall.log`, `osh.log`, `pmac-*.out`, `dbg-*.out`, `recog.out`, `cmpv.out`).

VERDICT: BLOCKING (only on rc/message changes on invalid programs)

No miscompile, no regression on valid code, no new fatal on valid code, no perf regression.

## BLOCKING (by rule): rc and diagnostic changes on invalid programs outside the worker's 12 rc 1->0 and 4 message-number cases
- Scope: 361 files of the first reviewer's 7420-file form matrix (`rg2`); every one is an invalid program (plus 2 valid ones that are now accepted).
- Cause: the fold makes `*&x` diagnose exactly as plain `x` does (confirmed on the parent with the plain spelling: `rep/q1`, `q3`, `q4`).
- Reproducers (`cr/rep/`), parent -> branch:
  - `int x; int main(void){ return (*&x)(1); }` (r1): rc 0 (invalid accepted) -> E0808 "called object is not a function" (100 files)
  - `(*&x)[1]` (r2): E1002 -> E0602 (150 files)
  - `int *x; (*&x)(1)` (r3): rc 0 -> `dcc: fatal: MIR emission is required` (12 files; plain `x(1)` on the parent gets the same)
  - `void *x; *&x = 1;` (r4): rc 0 -> E0920 (5 files); `void *x; (float)*&x` etc. rc 0 -> E1002 (14)
  - `struct S *x; (*&x)(1)` (r6): rc 0 -> E1002 (78+)
  - `const int x = 1; return *&(x);`: E1002 -> rc 0 (2 files, valid code now accepted)

## Compared table
| Corpus | Size x modes | Result |
|---|---|---|
| rg1 | 4271 x 8 | only the worker's 16 files (12 rc 1->0, 4 "too large" count moves) |
| rg3 (gen4) | 1200 x 8 | 9 valid programs now accepted; oracle PASS |
| rg2 (matrix) | 7420 x 3 | the 361 files above |
| gen2-4 oracle | triaged candidates | no real regression: the parent on the `*&`-stripped source gives the same wrong result for all 17 (g0239 g0385 g0177 g0323 g0392 g0398 g0191 + 10 more) |
| tptrcnd | 8 modes | `.mac` byte-identical to the parent |
| recognizer variants | 263 variants + 150 mutants | 0 false accepts, 0 B-WRONG; 12 variants accepted by the branch only, all pure `*&`-spelling variants |
| `sh/` (974 shadow and inline probes) | 3 oracle modes | 0 REGRESSION, 0 DIFF-WRONG, 12 FIX |
| `sh/` + variants (1387 files) | 8 modes | `.mac` diffs only in files containing `*&`; err/rc diffs only in the 4 FIX files |
| `-g` / `dcc-debug=lines` runtime vs clang | 70 folded programs | 70/70 OK |
| va_start | 351 spellings | rc and stderr identical to the parent |

## Non-blocking
- Most gen2 noise (746 SAME-WRONG rows) is a generator artefact: K&R definitions with `uint32_t` parameters called with int constants (UB at 16-bit int).
- `g0385` runs away and `g0177`/`g0392` are wrong on the parent with the `*&`-stripped source too.
- 4 inline `*&p += k` programs hit the parent's "MIR emission is required" fatal and now compile (a fix).
- The fold does not always equal the plain spelling's code: `(*&p)[1]` and `*(*&p) += k` with an `int *` parameter differ from `(p)[1]`; the same size as the parent's, not a regression.
- `-gline` no longer emits `;@dcc-loc` blocks at removed `&local` sites (metadata only).

## New parent bug
- `(*&fp)(k)` with a function-pointer variable calls through `&fp`, empty output; unfolded by design, parent == branch. `gaps/S3p7c1x01-funcptr-deref-addr-call.c`.

## Tests
`scripts/tests/test_s3p7c.py` fails on the parent (39 subtests) and passes on the branch; `tstarand` output == clang == gcc == baseline (passes on the parent too, which compiles it to a larger COM: 7680 vs 6400 B, what the appended perf row guards); the two diagnostics tests are guards that pass on both trees by design; exactly one row appended to `perf_baselines.csv`. The `mir_addressed_ident_deferred` removal was reasoned through only (no tooling run by the reviewer; the worker's census and `verify-batch.py --deadcode` cover it). Sanitizers and timing were done by the worker.

## Orchestrator waiver
Every one of the 361 changes makes the branch emit the diagnostic that the PARENT emits for the plain spelling `x` (the reviewer verified each group), i.e. it is the identity C11 6.5.3.2p3 requires; in the groups with an rc change the parent silently ACCEPTED an invalid program or rejected a valid one. No valid program changes behaviour, nothing regresses, the reviewer itself recommends no code change. The worker's claim "diagnostics and return codes unchanged" was wrong for invalid code, so the commit message was amended (message-only; branch unpushed) to state the change, with the group list above: `9642a17a`, gate `full PASS` re-run for that sha (`probe/S3p7c1/gate-amended.log`). Same waiver pattern as the S3p1 fourth review. Optional follow-up (not done): a `tests/diagnostics` test pinning `(*&x)(1)` / `(*&x)[1]` on an int object.
