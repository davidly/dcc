VERDICT: BLOCKING

# S3p1 3rd review, head 190d5402 (parent dfc5696d)

The state-neutrality claim of the record-only replay ("leaves no globals behind") is false: the replay still
leaks two pieces of global state, and they change the .MAC of VALID programs (rc 0) and the partial .MAC of
invalid ones. stdout, stderr and rc are identical everywhere I looked; only the .MAC differs.

## BLOCKING 1: string pool numbering/order (`nstrings` / `strings[]` not restored)

Reproducer: `probe/S3p1/cr3/blocking4_string_pool.c` (rc 0 in both, 7/7 modes differ).

    puts("first-string");
    { enum { a = 1 };
      for (long a = 0; a < n; a++) { static const char *sp = "static-pool-string"; ... } }

The block-local enumerator shadowed by `for (long a ...)` makes scan 1 reject the statement. The replay then
parses the block static's initializer (`parse_global_init_list`), which calls `add_string` during scan 1,
before generation adds "first-string". Parent: `ld hl,S0`, "first-string" is S0. Branch: `ld hl,S1`, the data
labels S0/S1 are swapped and the static's `dw S1` becomes `dw S0`.
`drop_globals_from` drops the backing global but not the strings it pointed at.
Any static initializer holding a string literal triggers it, so these shapes all differ:
`static const char *p = "..."`, `const char *t[] = {"a","b"}`, `static struct {const char *s;} = {"x"}`,
`"ab" "cd"`, `char *n[2][2]`, a nested block static, a static string next to a function pointer.

## BLOCKING 2: `_Z%04d` assembler-name numbering (`nasm_names` not restored)

Reproducer: `probe/S3p1/cr3/blocking5_asmname.c` (rc 0, 7/7 modes differ).
`static int sg; ... { enum {a=1}; for (long a...) { static int *pi = &sg; } }`. The replay asks
`asm_name_for("sg")` first, so the mangled name numbering `_Z%04d` of the later symbols moves
(`_Z0002` in the parent, `_Z0001` in the branch).
This also fills `asm_names` (MAX_ASM_NAMES 2048) faster than the parent does.

## Suggested fix (verified)

In `ast_scan_rejected_stmt`, save `nstrings` and `nasm_names`. After the walk, pop the strings
(`free(strings[--nstrings])`, set the slot to NULL) and restore `nasm_names`.
I tried exactly this in a throwaway tree: 856 files x 7 modes (all shapes below plus the reproducers)
become identical to the parent. A regression test on blocking4/blocking5 is missing and should be added.

## Compared against the parent (mac/out/err/rc), modes plain, -g, -gline, -fstack-check, -fno-narrow,
## DCC_BIND_AUDIT=1, DCC_S3P1_VERIFY=1

| corpus | files x modes | result |
|---|---|---|
| my 2nd-review blockers (blocking2_anon_diag, blocking3_anon_g, sh/g3) | 3 x 7 | identical: FIXED |
| cr2 m6 (800 mutants), sh, rj, rjm, inv, cap | 2757 x 7 | identical |
| tests + diagnostics + cr sg5/sg/big/sh/mut1/m/m2 | 1962 x 7 | identical |
| 33 new payload shapes in a rejected `for` (gen_st.py) | 33 x 7 | 11 shapes differ: all contain a static string/address initializer (BLOCKING 1/2) |
| 799 token-deletion mutants of those shapes | 799 x 7 | 1463 diffs, ALL mac only, all the two causes above, no out/err/rc diff |
| 17 shapes with an error inside the rejected statement (gen_bad.py) | 17 x 4 | stderr/rc identical; partial .MAC differs in 8 (string pool) |
| macro/#asm/goto/label/typedef/enum/struct/anon/proto/extern/float/long/nested payloads | all | identical |

State classes that I checked and that are NOT leaking: `nused_extrns` (extern list order), `ndefs`
(`#define`/`#undef` inside the replay), the struct/field/typedef tables and the anon counter (and `-g` records),
`nenum_consts`, label ids, `static_local_seq`, local `extern` refinement of an incomplete array or a prototype
(h03, h04, h05), `#asm`.

## Other checks

- `incomplete.build`/`incomplete.*` = 0 on all 1380 valid-ish files (tests, sg5, my shapes, S3p3a corpora); no abort in the verify build on any of them, nor on the mutants.
- ASan+UBSan sweep (`sansplit`, plain/-g/verify): 2655 files x 3 modes, no finding. `drop_globals_from` is in-range and newest-first, which is correct.
- Cost: 5 biggest tests x1.00 (rss 0.97-1.01); 6 files with 400..1000 rejected blocks per file, up to 3 deep, with statics, x0.99..x1.17 (the 1.17 is a 0.06 s file); 2400 replays against a table of 240 structs / 500 typedefs x1.01-1.03. No quadratic behaviour.
- New tests: with `drop_globals_from` removed the "no dw 3" test fails (on 50dde40f too); with the anon-counter restore removed the E0541 test fails; with the struct/field table restore removed the `-g` and `-gline` tests fail. All three tests are meaningful. `test_s3p1.py` 10/10 OK. perf baseline: one appended row.
- Not run: MIR host and debugger host tests (worker reports 7/7 and 10/10), fuzzers, `--leak-check`.

No new parent bugs (the E0520 enum redeclaration in a `static inline` from review 2 is already in my notes).
