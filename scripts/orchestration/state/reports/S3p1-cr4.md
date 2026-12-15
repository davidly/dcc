VERDICT: BLOCKING (one item, performance rule only; see "Cost"). Everything else is clean.

# S3p1 cr4 — 4th hunt review of `bind/s3p1` head `f66c3600` (parent `dfc5696d`)

## BLOCKING (by the >3x rule; practical severity low, orchestrator may waive)

**Replay cost is O(total initializer data of the whole TU) per replayed statement.**
`replay_save` -> `sym_tables_save` (`dcc_symbols.c` ~708) deep-copies the `init_labels` (64 B/elem) and
`init_sizes` (4 B/elem) buffers of EVERY global, and `replay_restore` -> `sym_buffer_restore` copies them back
(or frees/adopts). Nothing in the replay needs those copies unless it re-parses an initializer of an existing global.

Repro (generator kept at `probe/S3p1/cr4/gen_rj5.py`, MAC identical, rc 0 both):

    python3 gen_rj5.py 120 16000 0 40 10 u.c     # 120 tables x 16000 ints (1.9 M elements, 9.3 MB), 40 fns x 10 rejected blocks
    parent 0.86 s / 184 MB   head 3.44 s / 316 MB   => x4.0 cpu, x1.7 RSS (best of 3, cost4.py)
    M=1  (40 replays)  parent 0.56 s head 0.84 s  x1.5
    M=10 (400 replays) parent 0.86 s head 3.44 s  x4.0
    M=20 (800 replays) parent 1.61 s head 6.85 s  x4.3    => +6.5 ms per replay, linear in replays x init size
    also 200 x 8000 tables, 40x10: x3.7.

Not crossing 3x: realistic sizes. 4 x 16000 elements x 1000 replays x1.22; 8 x 16000 x 960 x1.38; 60 x 8000 x 1000 x2.6;
100 x 8000 x 1200 x2.7; tests/*.c total x0.995. Crossing needs >~1.2 M initialized elements AND ~400 rejected
statements (block-local enumerator shadowed by a `for` declaration). In tests/*.c the only replaying file is ts3p1.c.
Smallest fix: do not deep-copy buffers up front; copy a global's buffers lazily, when `add_global` hands out an
existing entry during a replay (the only way the walk can rewrite an existing initializer), and save only
`init_count`/`init_cap`/pointers for the rest.

## Compared (parent `dfc5696d` vs head; MAC + stdout + stderr + rc, partial MAC of failed compiles included)
8 modes = plain, -g, -gline, -fstack-check, -fno-narrow, DCC_BIND_AUDIT=1, DCC_S3P1_VERIFY=1, -c; `--leak-check`.
- cr3 repros blocking4/5, blocking2/3, g3, 33 payload shapes + 799 mutants, 17 error shapes, h-set: 859 files x 8: identical.
- NEW 180 payload x context shapes (20 payloads: extern refine/forward, local protos, VLA, `__func__`, nested rejected,
  statics, tag/enum/typedef shadowing, compound literal, string init, pointer init, init lists, macros; 9 contexts:
  direct, switch/case, do-while, after label/goto, 3-deep, while, if, inside a rejected for, static inline called 3x)
  + 720 token mutants + 501 + 251 mutate.py mutants (stmt-dup, ident-swap, paren-del, const-change, token-dup/delete):
  1650 files x 8: identical. Every one of the 180 replays (`scan1.replayed_rejected`>=1, verify aborts 0).
- tests/ + diagnostics 1005 files x 8, cr2+cr+S3p3a/cr 4601 files x 8: identical.
- timesplit --tests (mint, exclusive, 3 rounds): TIME PASS, median 0.996, max 1.049, total 0.995.
- sansplit (ASan+UBSan, plain/-g/verify): 960 files and tests+799 mutants with `--leaks`: SAN PASS, no finding
  (no double free/leak in `sym_buffer_restore`, nested replay (c8), inline clones).
- oraclesplit (180 printing programs x default/nonarrow/nopeep vs clang): REGRESSION 0, MODEDIV 0.
- `incomplete.*` counter audit (DCC_S3P1_VERIFY=file): 0 on every rc=0 file (tests, 4601 old, 900 new); non-zero only on
  rc=1 invalid programs (`incomplete.build`, 686 files). Verify build: no abort/crash caused by S3p1.
- Asm-name limit probe (2000 + 100..200 statics in a rejected block, normal/static-unused/inline-unused/inline-used):
  parent and head both fatal identically at the same count (the replay never peaks above the real build).
- Host tests: MIR 7/7, debugger 10/10, `test_s3p1.py` 12 OK.
- New unit tests: both rework-3 tests FAIL on `190d5402` (throwaway build) and pass on head; all replay-output tests
  PASS with the PARENT compiler (expected values come from the parent).

## Partial-MAC caveat
0 of my 17 error-in-replay shapes differ; no partial-MAC difference anywhere in 6.3 k files (including ~1.5 k invalid).
If one is ever found: NON-BLOCKING when stderr/rc are identical (dcc returns rc!=0, dccmake `run_cmd` stops on rc!=0,
no usable binary).

## Non-blocking / parent bugs (not caused by the series)
- `gaps/S3p1cr4gx01-nc0_enumshadow.c`, `gaps/S3p1cr4gx02-nc0_tagshadow.c`: parent miscompile (result off by 1 vs clang) when a
  block-local enum/tag is defined inside a `for (long a...)` body that shadows an enumerator.
- parent segfault on `cr/mut1/ts3p1_m032.c` (already in gaps as S3p1x253; depends on source path length).
- parent rejects `static struct {..} st = {..}` in a block ("MIR emission is required") and block-scope `static` function prototypes.
- Cost side note: peak RSS rises by one extra copy of all initializer buffers per replay (x1.7 on the 9 MB repro).
