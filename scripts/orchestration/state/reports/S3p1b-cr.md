VERDICT: NON-BLOCKING ONLY

Hunt review of `bind/s3p1b` head `ff575017` on parent `65b68aca` (agent cr-s3p1b, 2026-12-10). Saved by the orchestrator from the agent's final reply.

## BLOCKING
None.

## Compared

| Corpus | Size x modes | Result |
|---|---|---|
| rgsplit, reserved-name collision files (`colA`, `colB`, `nocolA`, `gen_col.py`) | 3100 files x 8 modes (plain, -g, -gline, -fstack-check, -fno-narrow, -c, DCC_BIND_AUDIT=1, DCC_S3P1_VERIFY=1), `--leak-check` | identical, no `#d` leaks |
| rgsplit, ordinary valid C with block statics before a rejected statement (`blkA`, `blkB`, `blkN`, `gen_blk.py`) | 3800 files x 8 modes, `--leak-check` | identical |
| Instrumented build (claim buffer tails poisoned, `exit(96)`/`exit(97)` checks for modified unclaimed entries and restore mismatch) | 12029 files x 2 modes | 0 `.mac`/stdout/rc diffs, no check fired (the 11530 diffs are `err` only, from the trace lines) |
| oraclesplit vs clang (`nocolA`) | 700 files x 2 modes | REGRESSION 0, DIFF-WRONG 0, MODEDIV 0 (SAME-WRONG = parent bugs below) |
| sansplit ASan/UBSan/LSan (`--leaks`) | 6200 files x 3 modes | SAN PASS |
| timesplit, `bee` exclusive (3 rounds) | 4 synthetic files x 2 modes | max 1.002, total 0.113 |
| `test_s3p1` | 12 tests | OK |
| Dead code | clean copy | 103 (limit 103) |

Hunt areas: (1) every writer of `init_labels`/`init_sizes`/`init_count`/`init_cap` gets its `Sym` from `add_global`; the claim copies exactly `init_count` rows and sizes the buffer at the saved `init_cap`; no reader looks past `init_count`. (2) `replay_save`/`replay_restore` are paired with no early exit; no setjmp/longjmp; statement expressions unsupported so no nested replay path. (3) `globals[]` is a fixed `MAX_SYMS` array so claim indices stay valid. (4) no leaks, double frees or sanitizer findings. (6) timing:

| Synthetic corpus | plain | -g |
|---|---|---|
| u1: 120 tables x 16000 ints, 400 replays | 0.071 | 0.048 |
| u2: 2000 tables x 2 ints | 0.80 | 0.56 |
| u3: 1800 plain globals | 1.002 | 1.001 |
| u4: 600 tables x 64 ints + 1400 globals | 0.80 | 0.57 |

## NON-BLOCKING
**The claim path is reachable by ordinary valid C, and no test covers it.** (`src/dcc/dcc_symbols.c` `sym_claim_init_buffers`, `scripts/tests/test_s3p1.py`.) The worker's report said no source makes the claim path do a real write; a static declared in the same block as a gate-rejected statement does. The same `.mac` as the parent; the instrumented build printed `CLAIMDATA`:
`{ static int x[3]={1,2,3}; enum{a=1}; for(long a=0;a<n;a++){...} }`
The block probe creates `__sl<f>_<k>`, then the replay's `add_global` hands out that entry again. With `static int *p=(int[]){...}` the claim is rewritten with a real content change, because `global_compound_literal_seq` is not restored. The `blk` corpora hit the claim path in 3569 of 3800 files; the S3p1 corpora and the gaps directory hit it 0 times. Suggested fix: add a shape like the above to `SHAPES`. Probes: `probe/S3p1b/cr/t/r1.c` to `r3.c`.

## New parent bugs (also in `65b68aca`, identical output in both trees; reproducers in `gaps/`, NOT logged)
- `gaps/S3p1bcrx330-static-seq-collision.c`: valid C rejected with `DCC-E0906 array initializer list expected near '&'`. A nested block's static shares a backing name with a later sibling static in the outer block (hypothesis from the `__sl` numbering).
- `gaps/S3p1bcrx331-static-seq-collision-wrong-value.c`: silent miscompile; clang prints 95, both trees print 83 (`long v2[3]` emitted as words).

## Summary
Lazy claim logic held up everywhere: byte-identical to the parent over 6900 files x 8 modes and the 12029-file instrumented run; oracle, sanitizer, timing and unit tests clean; synthetic timing case drops from x4.0 to about 0.07 of the parent; no shape slower.
