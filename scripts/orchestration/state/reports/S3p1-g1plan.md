# S3p1 G1 investigation + Phase 1 plan changes (addendum to S3p1.md)

## G1 result: GO (flake is not caused by the pre-pass)

Evidence (all measured, scripts in `probe/S3p1/`):
1. Control, interleaved A/B x6 with `rgsplit2.py` (rgsplit + `rg-run2.sh`, which keeps the pair and prints `EVID` lines on any diff):
   base2 vs base (both gate-off) 6/6 PASS; prototype ON (`DCC_S3P1=3`) vs base 6/6 PASS (1000 files x 5 modes each, 12 runs, no flake, so no pair to diff).
   Wall per run once hosts were free: 41-47 s (ctl 41/44/42, ON 43/47/46/43); the first run waited 433 s in the queue behind other workers. Budget Phase 1 final gates at ~45 s per RG run plus queueing.
2. The flake reproduces on the BASE build. Tight loop, 4 concurrent compiles, `setarch -R` + `MALLOC_*` variants, md5 of the MAC (version line removed), only while the machine was loaded (my rg runs + other workers):
   - `tretnar` base: 11/1500 MACs truncated (1884 bytes instead of 2891).
   - `tdecinit -fstack-check`, `tfuzzcl3`: prototype gate-off build 10/1500, 8/1500 and 11/1500 truncated (1496/3846, 79 and 8717 of 13811 bytes).
   - `tfimret -gline`: ON build 13/1500 truncated (3915 vs 5460).
   Same variants rerun after the load dropped: 0 bad in 18000 + 27000 compiles (base, off and on). So it is load/environment dependent, same rate class on all three builds.
3. Mechanism that matches the signature (MAC differs, rc and stderr equal): dcc ignores write errors on its output. `dcc.c:2434` `fclose(g_emit_sink.stream)` is unchecked and nothing checks `ferror`; with `ulimit -f 8` (RLIMIT_FSIZE, SIGXFSZ ignored) the base compiler exits rc 0, no stderr, MAC truncated at the limit (8192 and 1024 bytes in my two runs). Any failed write of the output file (ENOSPC, EDQUOT, EIO) gives exactly a silent short MAC. Not proven: which write failed in the loaded window (df showed 2.7 GB free on /tmp, 46 GB on /; dmesg is not readable by me). Deferred static bodies go through `tmpfile()` (`dcc_func.c:3756`), also unchecked on write.
4. Attribution: `tretnar` (base reproduces it), `tdecinit`, `tfimret`, `tfuzzcl3` = silent short-write class; all 3 flakes of the earlier runs had equal rc/stderr with a different MAC, consistent with it. The pre-pass is not needed to explain any. Gate-off prototype binary and base both flake, so the control that mattered is the base itself.
Pointer-order suspects: `s3p1.c sym_in` compares pointers into one array (defined), `ast_value_cache` is keyed by node address but stamped per outer call; none matched a failure. Phase 1 will replace pointer-range checks by stable keys (gen,pos,seq) anyway.
Gap filed: `~/dcc-plan/gaps/S3p1x251.c` (silent short write, rc 0).

## Measured audit of the state the pre-pass leaves behind (blocking item 1)

Method: run with `DCC_S3P1=23` (record+pre-pass+image digest) after my rollback over 927 corpus files (plain mode, 6077 functions; `ic/*.log`, `imgdiff.py`): every data/bss word that differs before vs after the pre-pass, by symbol. This is the residual of the prototype (the 3-field globals restore was applied), i.e. what a complete transaction must also handle. The image digest I used so far in G1 covered only the "live" tables; this one is the whole data/bss image.

| class | symbols (functions in which it differs) | needed treatment |
|---|---|---|
| A first-lex effects, persist by design | `src`,`src_len`,`g_src_generation`,`g_srcline_table`,`g_srcline_built_for_generation` (738-786), `ndisabled_macro_ranges` (784), `arg_rescan_macros` (10), `defs`,`ndefs` (`#define` in a body, 34), `mp_` (914), `opt_stack_check` | allow-list; prove idempotence: END-OF-FUNCTION whole-image digest ON vs OFF must be equal (stronger than output equality), splice positions equal (G4) |
| B append-only tables | `strings`,`string_len` (1177), `enum_const_names/values` (17-19), `typedefs` (4), `struct_defs`,`field_defs` (172, anon/local tags), `ulabel_*` and `nasm_names`,`asm_names` (28/26), `block_*` bases and scope ids (1663), `ast_block_decls` (214), `ast_switch_cases` (81), `for_scope_*`,`block_rename_*`,`static_rename_*`, `forren_*` (92-356), `prototype_arena` (17) | count truncation (prototype does it for globals/hash/enums/strings/struct/field; must add the rest or prove stale-beyond-count) |
| C in-place mutation of existing entries | `globals` (15 functions: `needs_extrn`, `deferred_body_needed`, `funcptr_result_prototype`; reviewer adds block-prototype qualifiers/flags/proto arrays), `typedefs` (redefinition updates), `struct_defs` (`is_complete`/`scope_depth` completion), `g_ident_counts[].declared` (207), `g_addr_cache_arrays`+`g_addr_cache_array_count` (33), `g_conflict_reported_pos` (1) | snapshot of the used prefix (`globals`, `typedefs`, `struct_defs`, `field_defs`, `g_ident_counts`, addr cache) restored by memcpy, no per-field hooks; `declared` set early is also an ORDER change for scan 1 that output equality did not catch: it must be restored |
| D scalars | `g_vla_scope_off`,`g_vla_fwd_gotos`,`ulabel_vla_*`,`flow_scope_depth`,`g_scope_watermark`,`metadata_switch_vla_depth`,`g_licm_inline_expand_stack`,`g_base_type_calls`,`g_for_init_reject`,`g_parse_type_was_enum`,`typedef_scope_base`,`ast_block_enum_*`,`main_arena`/`g_ast_arena` marks, `g_frame` | save/restore struct `S3p1Saved` by listing each; the digest proves completeness |
| E pointer-keyed caches | `ast_support_cache(_stamp)`, `ast_value_cache(_stamp)` (3300) | bump stamps after the pre-pass (arena addresses are reused); not output relevant |
| F prototype-only | `s_*`, `g_s3p1_*` | not production |

Not visible in a data/bss diff (heap): the macro/`src` heap and AST arena contents; must be hashed explicitly (src bytes, srcline table, `main_arena` used prefix). Max-frame and inline recording (reviewer) did not change in any of the 6077 functions; keep them in the digest to stay proven.

## Phase 1 plan changes (for rd-s3p1 items 1-6)

1. Transaction: save the used prefix of every class-C table and the class-D scalars, truncate class-B counts, bump class-E stamps; class A stays and is covered by the ON == OFF end-of-function whole-image digest. Test-only build option `DCC_S3P1_VERIFY` (hash of every class B/C/D table + `src` + arenas before/after) asserted `abort()` on any diff over the whole corpus in 5 modes via `rgsplit --env`; zero diffs is the gate. No `ast_bind_begin` use (it fatals on statics, sets the overlay flag).
2. Flake gate: RG is run with `rgsplit2`-style evidence capture; a flake whose pair differs by truncation is attributed to the output-write class and rerun; a non-truncation diff blocks. Also file the unchecked-write fix as an unrelated batch.
3. Proof coverage: compare `decl_end`, `scope_end`, `has_init`, `kind`, `declared_type`; namespaces (ordinary/tag/label/typedef/member) in the key; duplicate `(gen,pos)` is an error counter (fails the shadow), not a silent discard; per-class counters, each required zero except named known classes. `bind0` is not blanket-exempt: each of the 30 current mismatches is a name-keyed barrier kind (list in S3p1.md Q4); Phase 1 classifies them one by one in a test table and fails on a new one.
4. Scope end: compound ends recorded at the closing token; unbraced `for` bodies get a dedicated statement end (`end_pos` stays for that). Tests for expanded braces/includes, labels, cases, dead spans. I do not claim `end_pos` fails for braced scopes.
5. Cost: one producer always (no env gate), comparisons gated; index scopes (per-scope sorted array / hash by name) instead of the quadratic lookup; report time and memory of tbigfunc/fint/cint vs parent.
6. Later batches (notes only): preserve callee-owned identities across inline cloning (S3p4); shadow narrowing STATE effects, not only decisions (S3p5); keep semantic flips separate from neutral flips; the typed-shift regression of `T1-rd.md` gets its own repair and an oracle test (S3p7).

Cleanup state: `bind/s3p1` worktree reverted to clean (patch saved in `probe/S3p1/s3p1.patch` + `dcc_s3p1.c`); `s3p1-base2` worktree left for the controls (remove when you say).
