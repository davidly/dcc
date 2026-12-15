VERDICT: NON-BLOCKING ONLY

# KV1 hunting code review: bind/KV1 @ 7af7d1ab (parent 0d77ec67)

Reviewer worktrees (mine, the worker/parent trees were only read or run): `/home/dave/dcc-wt/cr-kv1` (normal build) and `/home/dave/dcc-wt/cr-kv1-san` (ASan+UBSan, `-O1 -fno-sanitize-recover=all`). Probe artefacts: `/home/dave/dcc-plan/probe/KV1/cr/`.

## BLOCKING findings

None. I found no regression versus the parent, no output change, no state leak, no sanitizer finding on valid input or on a table the generator can emit, no dead-code increase and no build break. The two test-gap items in N6 are the only candidates for the brief's "test that doesn't fail on a broken implementation" rule; I rated them non-blocking and explain why there.

## What I covered

| Area | Result |
|---|---|
| Build | Normal and ASan/UBSan builds OK. `-std=c11 -Wall -Wextra -O2 -fsyntax-only`: gcc on `dcc_mir_kview.c`, clang on `dcc_mir_kview.c` and `dcc_mir_machine_emit.c`: no warnings. `gcc -std=c89 -pedantic` complains only about `long long`/`ULL`, which the repo already uses (`-std=c11`). No `//`, VLA, designated initialisers or `%zu`. |
| Unit tests | `scripts/tests/test_mir_kview.py`: 6 tests OK in both trees, including under ASan. |
| Regression vs parent | `rgsplit.py cr-kv1 vs s3p7g-base`, tests plus `S3p7c/mut`, modes plain and `-c`, no `--hosts`: **RG PASS, 3517 files x 2 modes identical** (mint, 277 s). This covers the dormant empty-table state, so the hook 2 refactor (67 kernels moved into `mir_emit_spilled_semantic_chain`) changes no output. |
| State leaks, identity table | I built D=T identity records for every function of the 484 small `tests/*.c` through the generator's own `build()`/`render_table()` (3180 records; 4805 with the mut corpus). I compiled all 484 files with the ASan dcc, the table and `DCC_MIR_KVIEW_REPORT=1`: **26598 view attempts fired, 0 ASan/UBSan findings, 0 output differences** against the no-table compile. The only deviations are `tstdc` (`__TIME__`) and `tgnuexpr` (rc=1, also without a table, so not caused by the views). Rejected attempts re-run the kernels (label and counter side effects) and still changed nothing. |
| Restore completeness | By reading and by the sweep: `insns`, `count`, `capacity`, `next_value` and the use/label cache generation (`mir_invalidate_use_cache`) are restored. `free(mir.insns)` is correct even if a kernel reallocs the view. |
| Hook 1 | Reasoned: the dropped `!mutated` guard is safe, restore returns the mutated insns before the mutation is undone. Test 4 exercises it. |
| Cost | Empty table: one flag test per site (`mir_kview_ready`, `table_count==0 && !report`). A 4805-record table adds about 0.01 s per compile (tpeepi 0.02 to 0.03 s; the parent takes 0.02 s). The lookup is a linear `strcmp` scan, which is fine at that size. |
| Immediates | The digest folds `long immediate` to 32 bits. dcc wraps constants to 32 bits before MIR (`4294967297L`, `1UL<<33` in `imm1.c`/`imm2.c`: no immediate of 8 or more digits in the dumps), so there is no collision and no host dependence. |
| Digest sensitivity probes | Dimension swap `a[2][3]`/`a[3][2]` (`dg1`/`dg2`), unused nested-block locals (`dg3`/`dg4`) and struct size `{4 int}`/`{int,char}` (`dg5`/`dg6`): the kview digests all differ. In `dg5`/`dg6` the repo's `mir_numeric_shape_hash` is identical while the kview digest differs, so the kview digest is not strictly weaker than the repo's shape hash. |
| Corrupt-table probes (ASan) | See N2 and N3. |
| Bigger-D tables | `n1.kvt` (d_count 76 > count 75, nop tail, which the generator can emit) and `n2.kvt` (d_next_value 60 > 48) on tphi `main` through hook 1: fire, restore, ASan/UBSan clean. |
| Test mutation | In my own worktree (reverted afterwards, `git status` clean, rebuilt, tests OK). See N6. |
| Dead code | `verify-batch.py check ... --deadcode` run on my identical worktree: **103 entries, limit 103, PASS**. The `gate` line only fails there because the gate history lives in the worker's tree, where `7af7d1ab full PASS clean` is present. |
| Build lists / docs | Only `src/dcc/CMakeLists.txt` names `dcc_mir_kview.c`, and it is added. `build-dcc.py` picks it up (it built). The "Kernel views" section of `00-architecture.md` matches the code except for the wording noted in N4. |

## Non-blocking findings

**N1. The generator double-escapes `n`/`bn` text overrides, so a view gets the wrong name.** `scripts/kview-gen.py` `render_table` runs `escape(v)` on dump text that is already `%HH` escaped (`a%20b` becomes `a%2520b`), and the loader unescapes only once, which gives the literal `a%20b`. `render_inc` embeds the escaped text through `c_string` and the compiled-in applier never unescapes it. A D name that contains a space, `%`, a control character or a byte of 127 or more therefore yields a wrong view name in both the table and the `.inc` path. I reproduced it in memory with tpeepi `count_open` and the override `(1,'n','a%20b')`, which renders as `ovr 1 n=a%2520b`. Not blocking: no name with an escape occurs in the tests corpus or in the two shipped scenarios. Fix: unescape once in the generator, or stop re-escaping.

**N2. Loader heap overflow on `%X` followed by NUL (corrupt table only).** `mir_kview_unescape`, `dcc_mir_kview.c:331`. `sscanf("%2x")` accepts one digit, then `text += 2` steps over the terminating NUL and the copy runs on into the rest of the line, past the `strlen+1` malloc. Reproducer: `c1.kvt` (`record main%4 machine ...`), UBSan "store with insufficient space". The generator always emits two hex digits, so it cannot produce this.

**N3. Applier `int` overflow in the run bounds check (corrupt table only).** `dcc_mir_kview.c:638`, `run->from + run->count > d_count`. Reproducer: `c2.kvt` (`src 2147483647 0 2`) with tphi `main` mutated, which gives a UBSan signed-overflow. In a release build the wrapped sum passes the check and writes out of bounds. `covered += count` has the same issue. Runs that overlap while `covered == d_count` leave zero-filled insns. The most common corrupt shape (coverage not equal to d_count, `c3.kvt`) is caught with a clean `fatal: corrupt kernel view record`. The generator cannot emit any of these.

**N4. The digest leaves out function state the kernels read; the docs and the module header overstate it.** Not hashed: `mir.declared_*` (names, types, storage, offsets, sizes, dims, const values), `mir.alias_*`, `declared_count`, `next_label`, `next_inline_temp_id`, `opaque_count`, `dead_local_suffix_bytes`, `has_declared_register_object`, `sink_purpose` and the `opt_*` options. The kernels read `mir.declared_*` heavily (over 1000 references in the machine kernels), and the repo's own `mir_board_attack_semantic_payload` hashes them. The doc says "digest of the whole lowered MIR" and the header says "the digest covers the function facts the kernels read". I could not construct a wrong-fire scenario: all three obvious probes (see the table) change the digest through the insns or types. Not blocking, because no concrete scenario exists and the data is empty in KV1. It matters for KV2, which will bind real records. Either hash those facts or word the claim narrowly.

**N5. Per-function tables in the hook 2 preamble are sized from T, not from the view.** `mir_boolean_phi_true_labels`/`eliminated` (by T's `mir.count`), `mir_spilled_cfg_labels` (by T's `next_label`), `mir.backend_slots` and `mir_backend_slot_accessed` (by T's `next_value`) and the frame bytes. A record with d_count, d_next_value or labels above T's would feed those kernels undersized arrays. The generator can emit d_count > count only through nop-template tails. I did not demonstrate an overflow: `n1.kvt`/`n2.kvt` in the machine path are clean, and I did not probe hook 2 with D larger than T. A latent risk to check when KV2 records appear.

**N6. Test gaps: two mutants of `mir_kview_apply`/`restore` survive all 6 tests.**
- (a) Removing both `mir_invalidate_use_cache()` calls (apply and restore): 6 tests pass, the 26598-attempt identity sweep is unchanged, and `DCC_MIR_CACHE_VERIFY`/`DCC_MIR_QUERY_CACHE_VERIFY` find no mismatch beyond `tc89fadd`, which already fails on the parent.
- (b) Removing the `mir.capacity = saved->capacity` restore: 6 tests pass and the sweep is unchanged. It is a heap overflow whenever d_count exceeds T's allocation, but no test has such a record.

I rated these non-blocking because both mutants are equivalent on every shipped input and every identity record (D=T), and the module is dormant. A strict reading of the brief's test rule makes them the two candidates. Suggested tests: a record whose D is materially larger than T and renumbers values, under ASan or the cache-verify env var. The restore digest check also does not cover `capacity` or the cache.

**N7. Minor diagnostics.** `mir_kview_dump` keeps `static char function[2][64]`, so a name of 63 characters or more never `strcmp`-equals its truncated copy and `call` always resets to 0 (diagnostics and generator selection only). The loader reads lines with `fgets(4096)`, so an over-long line is silently split (the generator emits 8 runs per line at most, so this is not reachable).

## Not covered / limits

- `rgsplit` cannot test the table-loaded modes: its hosts do not have local table files and `--extra` rsyncs only `.c`/`.h`. I used the local 4-way identity sweep instead (`run1.sh`).
- The identity sweep covered the 484 small tests, not the mut corpus. Dumping the mut corpus produced 24 GB and filled the disk to 100% for a while. I deleted the dumps and the disk is back to about 79%; other workers may have briefly seen a full disk.
- No `sansplit`/fuzz run with a table, no hook 2 probe with D larger than T, and no probe of `deferred_*` type fields under unrelated struct declarations (the effect would be a missed fire, not unsoundness).
- Mutation edits were made only in `/home/dave/dcc-wt/cr-kv1`, then reverted and rebuilt. `/home/dave/GitHub/dcc`, `dcc-wt/kv1`, `dcc-wt/s3p7g-base` and `tests/perf_baselines.csv` were not modified. No stray processes of mine remain (the processes still running belong to other workers).
