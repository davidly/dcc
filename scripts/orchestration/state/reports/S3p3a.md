# S3p3a Phase 0 report

Worktree /home/dave/dcc-wt/s3p3a (bind/s3p3a), base 4794cd2c. Phase 0 only; no production change.
Scratch instrumentation: `probe/S3p3a/s3p3a.patch` (env-gated `DCC_S3A=1` trace, `DCC_S3A_REUSE=1|2` reuse prototype,
`DCC_S3A_CTX` pass filter). Output-neutral without the env vars (proved on the 20 probes). Tree reverted; nothing committed.

## Verdicts

| Gate | Verdict | Evidence |
|---|---|---|
| G1 plain MAC/COM byte-identical | **FAIL with naive position-key reuse** | RG (998 files x 5 modes, `--env DCC_S3A_REUSE=1`): plain-mode diff in `tests/tfpraw.c` (plain/stk/nonarrow); probes `forin11.c`, `loop18.c` also differ. 801/802 other files identical. |
| G2 key stable and unique | PASS | `(g_src_generation, tok_start_pos)` of the anon `{`: 0 sites with more than one generation; one entry per site with reuse (364 = 364 sites); stable and unique on all 20 probes. |
| G3 `-g` differs only by renumbering | **FAIL (not a pure bijection)** | Dead duplicate `;@dcc-struct`/`;@dcc-field` entries disappear, e.g. m1 4->2 structs, 8->4 fields; loop18 16->2 structs, 32->4 fields; nest8 6->3 structs, 14->10 fields. Survivors renumber, and ids are embedded in `;@dcc-var/global/field` type ints. |

## Root cause of the G1 failure (not a `same_struct_type` issue)

Hypothesis tested first and refuted: `same_struct_type` never saw two ids with the same position (trace printed nothing).

Actual cause: `ast_unique_field_by_name()` (`dcc_ast_classify.c:1985`) scans ALL `field_defs` for a name. Callers:
`ast_member_lvalue_type` (`->` on a call result), `dcc_mir.c:2800`, `dcc_mir.c:11497`.
In the base, the 2-3 duplicate anon entries per site give the same field name several times, so the result is
"ambiguous" -> NULL and a conservative path is taken. With reuse the name is unique, the fallback fires, and codegen changes.
`DCC_BIND_STATS` on `forin11`: base `A13.unique_field_ambiguous=16`, reuse `A13.unique_field=16`; frame -12 vs -14.
`tfpraw` main (block-local `union {float f; long l;} u`): base frameless, reuse builds an IX frame (-10).
Reuse in scan1, scan2, tags and scandecl alone gives 0 plain diffs; only reuse in real/replay (which sees the earlier
real-pass entries) changes output. So base output depends on dead duplicate fields (a latent accident).

Other `nfield_defs` whole-table scanners (candidates with the same sensitivity): `dcc_decl.c:1069,1089`, `dcc_expr.c:852`,
`dcc_global_init.c:1410`, `dcc_mir.c:7395,7413`, `dcc_func.c:3230,3250`, `dcc_ast_metadata.c:169`. They filter by parent id
or are only reached for named/global structs here; only `ast_unique_field_by_name` was shown to matter.

## Phase 0 table

| # | Item | Result |
|---|---|---|
| 1 | Census tests/*.c (804 files) | 155 files with anon defs; 364 sites (311 file-scope, 1 creation each; 53 function-local in 38 files). Creations: 503 without reuse, 364 with. |
| 2 | Local creations by context | scan1 59, scan2 59, real 49, real/tags 4, scan1/tags 4, scan2/tags 4, rec/tags 3, real/scandecl 5, real/replay 5. Mostly 3 per site; some 4, 9, 10, 15. Narrowing and ident-count passes never create anon entries. |
| 3 | Key stability | 0 sites with more than one generation. Stable on 20 probes: macro twice on a line, `##` paste, included body twice, inline callee, K&R, sizeof/cast, nested, anon member, arrays, for-init, two identical layouts, typedefs, shadows, macro-defined functions, tags-in-anon, loops, file-scope. |
| 4 | RG with reuse prototype | 76 DIFFs: plain `tfpraw` only (+ stk/nonarrow/g/gline of it); 37 g-mac and 34 gline-mac metadata diffs (expected); `tcapblk -gline err/rc` is a flake (rerun: base and reuse rc=0 in plain, -g, -gline). |
| 5 | Restore points / S2c / S2e8 | Bind span snapshots and restores `nstruct_defs`, `nfield_defs`, `g_anon_struct_counter`. The real pass parses an anon decl up to 3 times (tags, scandecl, replay); tags entries are not rolled back. Anon spans stay S2e8 barriers (`g_bind_tag_skip` cannot skip an anon body). Reuse works with all of these; the problem is only G1/G3. |
| 6 | Limits | `MAX_STRUCTS` 256, ids wrap at 255; reuse removes anon churn toward "too many structs" (a fatal error today becomes success: behaviour change to note). |

## Proposed key

`(g_src_generation, tok_start_pos)` of the anon `{` token, as for named local structs in `add_struct_def`;
only inside function bodies (`tag_scope_depth()>0`). File-scope anon structs are already created once.
Reuse the entry AND skip the replayed body (anon bodies are currently re-parsed and append fields; skip vs no-skip made no difference).

## Sites that create anonymous entries

- `parse_base_type` (`dcc_types.c` ~1186-1200): `sprintf("__anon_%d", ++g_anon_struct_counter); add_struct_def(sname,1,1)` on `{`.
- Error branch "struct/union name or '{' expected" in the same function.
- `add_struct_def` (~513) dedupes only NAMED local structs; anon get `scope_depth = 0`.

## Consumers of anon struct indexes / names

- `emit_debug_types_once` (`dcc_func.c` ~2053-2072): `;@dcc-struct` / `;@dcc-field` for ALL entries; consumer `m80c.c`. Ids in `;@dcc-var/global/field` type ints (`type/256 & 255`).
- Name checks `"__anon_"`: `dcc_func.c:3292` (bank API `pr:`), `dcc_mir.c:6779` (`mir_alias_struct_sub` -> ANON), `dcc_ast_bind_audit.c:683` (`tag_is_anonymous`, `struct_sig`).
- `g_anon_struct_counter`: `dcc_ast_bind_audit.c:175/779/848/1068` (snapshot, restore, tables digest).
- Struct-id/table users: `dcc_ast_metadata.c:166,214`, `dcc_ast_support.c:1649`, `dcc_decl.c:467,879,924,1042-1131`, `dcc_expr.c:80,838,852`, `dcc_global_init.c:1410-1476`, `dcc_mir_emit_common.c:47`, `dcc_mir_homed_cfg.c:635`, `dcc_mir_machine_scanners.c:4750`, `dcc_symbols.c:521,931`, `dcc_ast_build.c:332,2700,2946-2957`, `same_struct_type` in `dcc_ast_classify.c` ~2604-2791.
- Whole-table field scans: `ast_unique_field_by_name` (the G1-sensitive one), see above.
- No MAC output contains an anon id (plain mode); tests/scripts/docs pin no `__anon_` or `;@dcc-struct`.

## Options for the orchestrator

1. Keep G1 and accept G3 relaxed: make the fallback behave as before, e.g. keep `ast_unique_field_by_name` returning NULL for names that occurred in an anon struct (or count anon-struct field names as ambiguous). Needs an explicit "anon field name seen twice" marker, which re-creates the dependence on duplicates deliberately; MAC identical by construction but ugly.
2. Dedupe scan1/scan2/tags/scandecl only (real/replay stays distinct): 0 plain diffs measured, but loses the stable-id goal for the real pass, and `-g` still sheds dead entries (G3 still not a bijection).
3. Accept the output change in the 3 files and re-baseline, only if the user waives the byte-identical rule (the new code is arguably more correct; base picks the conservative path by accident).
4. Relax G3 in the brief to "entry set may shrink" (necessary in every variant that dedupes).

## Probes (`probe/S3p3a/`)

Tools: `census.py`, `probes.py`. Probes: `m1.c m2.c i3.c i3.h inl4.c kr5.c szcast.c typof.c nest8.c anonm9.c arr10.c forin11.c two12.c tdef13.c narr14.c shad15.c mfn16.c tagin17.c loop18.c msz19.c glob20.c`.
(`typof.c`: `__typeof__` unsupported, rc=1, not a bug.) Outputs in `o/`: `census.txt census_r0.txt census_r1.txt rg_reuse.txt probes.txt`. Patch: `s3p3a.patch`.
Probes under reuse: 18/20 plain-identical; `forin11`, `loop18` differ.

---

# S3p3a FINAL report: design D (merge after the parent-identical parse), commit fa678690 on main 9e9f2144

Branch `bind/s3p3a` = main `9e9f2144` (S3p3b merged) + ONE commit `fa678690` "Reuse function-local anonymous struct
definitions by source position (S3p3a)", not pushed. `s3p3a-base` = detached `9e9f2144` for every proof below.

## What attempt 1 (345dd8ea, section "attempt 1" further down) got wrong, and why

It reused the entry found by `(definition_generation, definition_pos)` and SKIPPED the later bodies: first writer
wins. Every pass of a function parses the same body in a different binding (the AST-build pass of an enclosing block
parses nested-block bodies before the replay has declared the block's locals), and the parent's last pass won. So:
(1) block-local `sizeof(gg)`/array bound/bit-field width in a reused body bound to the outer `gg` (loc01: 7 not 6);
(2) the parent's diagnostics inside the skipped body vanished (x06: parent's wrong rejection became silent
acceptance); (3) the `__anon_N` counter advanced more slowly, so `__anon_N` leaked into diagnostics text
(`incomplete type 'struct __anon_6'`). All three are consequences of not parsing the body the way the parent does.

## Design D

The body is parsed EXACTLY as in the parent every time (every diagnostic, `sizeof`, bound, bit-field width is
evaluated in the current pass's binding; the counter advances as before; the entry is created as before). Only
afterwards `merge_local_anon_struct()` (`dcc_types.c`, called after `parse_tag_definition` for `local_anon` entries)
tries to drop the fresh entry: it must be the LAST struct entry, complete, error-free, all of its fields `parent == sid`;
an older entry with the same `(definition_generation, definition_pos)`, `local_anon`, complete, error-free, equal
size/union/field_count/scope_depth/for_depth and an equal ordered field list (name, offset, size, type) is then
RENAMED to the fresh `__anon_N`, `nfield_defs`/`nstruct_defs` are rolled back and the old id is returned. Anything
else (different layout from a shadowed `sizeof`, a body with errors, a body that registered other tags) keeps both
entries = parent behaviour. No surviving slot is mutated beyond its name, so `ast_bind_begin/end` rollback cannot
leave a dangling field range, and AST nodes from an earlier encounter see an identical definition.
Both dead-duplicate dependences stay as explicit, commented flags (delete with Track T / S3p7):
`ast_unique_field_by_name` (a `local_anon` field counts twice) and `mir_note_declared_symbol` (a re-note of a
type naming a `local_anon` struct = type change). Nothing else changed in the compiler.
Files: `dcc.h` (`StructDef.local_anon`), `dcc_types.c`, `dcc_ast_classify.c`, `dcc_mir.c`, `compiler-bugs.md`
(BUG-214 FIXED row), tests `tlocanon.c`, `tlocansz.c`, `tanonmax.c` + baselines (from clang), 3 appended perf rows.

## Proofs on fa678690 vs 9e9f2144

1. **Premise re-measured on the rebased parent** (scan 2 gone; instrumented parent = ufntrace.patch + an `S3A-NOTE`
   trace in `mir_note_declared_symbol`, reverted afterwards, parent rebuilt and `git status` clean): reviewer corpus +
   my probes in 5 modes (4480 runs): 1285 `ast_unique_field_by_name` calls touching a local-anon field, all
   ambiguous, min total matches 5, 0 violations; 120 re-notes of a local-anon-typed name, all with a different type.
   `tests/` 4020 runs: 420 such calls, all ambiguous (min 6), 5 re-notes all differing. New tests + audit mode:
   424 and 257 calls, all ambiguous, 84 re-notes all differing. The two flags remain exact, and still needed (the
   parent's dead copies were load-bearing). Note the minimum is lower than before (5 vs 8) because there are fewer
   dead copies per definition now that scan 2 is gone: still >= 2.
2. **Reviewer's differential, whole corpus** (`probe/S3p3a/cr/drv2.py`: parent vs child, 11 modes plain, stk, nonarrow,
   g, gline, audit, auditg, ver, req, noexact, mod): 868 files (cr/ s s2 p h g q r r2, my cr2/ shapes, tlocanon,
   tlocansz, tanonmax) x 11 = 9548 compile pairs, parent compiles 6387 / rejects 3161, 103 diffs, ALL explained:
   - 88 = the 8 programs `cr/g/{of100,of254,of255,mf250,mf255,mf256,mf300,mf700}.c` x 11 modes: programs with
     100..700 function-local anonymous structs where the parent runs out of struct ids (256: fatal "too many
     structs", or silently full: later members opaque -> `E1002`/"MIR emission is required"). Child compiles
     of100/of254/of255/mf250/mf255 (rc 0 vs parent rc 1); mf256/mf300/mf700 genuinely exceed 255 distinct
     structs and are rejected in both (parent E1002 after the silent full table, child "too many structs").
     This is the intended id-limit relief.
   - 11 = `tests/tanonmax.c` (parent rc 1, child OK).
   - 4 = `s2/x02.c` and `cr2/a04.c` in the two audit modes: both builds die with the `bind audit` fatal on the block-local
     `typedef struct {..}` shape (parent bug, gap `gaps/S3p3ax2.md`), printing different type ints.
   Every other pair is byte-identical (MAC, stdout, stderr, rc), incl. x06/sh11 (parent's wrong rejection kept), loc01,
   sh03/08/10/13/15, x02/x03/x05, the 700 random programs, the e_anon1/e10/e11 diagnostics, and my new shapes:
   inline-recorded/cloned `static inline`, do/while, compound literal, enum-bound and shadowed sizeof, macro twice,
   nested anon-in-anon, anon in switch/for-init/loops, K&R, errors after the struct.
   (An earlier run in `req` mode (`DCC_MIR_REQUIRE_COMPLETE`) showed partial-MAC differences in `r/r00020`, `r/r00155`,
   `r2/r01132`: traced; the parent's struct table is at 256 when the later inline function is compiled so its members
   go opaque, child ns=7..17. Only on programs the parent already rejects: same relief class.)
3. **gate-auto full on fa678690: PASS** (build, unit, diagnostics, known-bugs, diff-check, perf-rows, focus tblfcons,
   tblkdtag,tfdf,tfpraw,tanonagg,tstruct,tunion,tlocanon,tlocansz,tanonmax, runall stack/nostack).
4. **rgsplit vs s3p3a-base** (1001 files x 5 modes), env unset and `DCC_BIND_AUDIT=1`: identical results; plain, stk,
   nonarrow differ ONLY in `tests/tanonmax.c` (3 types each, expected); `-g`/`-gline`: 39 + 34 `mac` diffs
   (+tanonmax). Resolver (`drv2 --modes g,gline` over those 39 files = 78 pairs): only `tanonmax` differs; the 76 others
   are dead duplicate `;@dcc-struct`/`;@dcc-field` removal + struct id renumbering (+ `dangling-fixed`, see below),
   0 MERGE.
5. **fuzzsplit BLK1 BLK2 FLT FRONT: PASS**, tallies unchanged: BLK1 161 ok + 39 limit-only (+51 frontend ok), BLK2
   171 ok + 29 limit-only (+51), FLT 118 ok + 2 INVALID (+51), FRONT 34 ok.
6. **Debugger host tests (ctest src/dcc_debug_host) 10/10; MIR host tests (src/dcc, DCC_BUILD_MIR_TESTS) 7/7.**
7. **Perf:** 3 rows appended (tanonmax, tlocanon, tlocansz), none existing changed (perf-rows step PASS).
   **Deadcode 103** (<= 103).
8. **BUG-214 (MAX_STRUCTS) test:** with S3p3b the parent needs ~2 entries per definition, so `tests/tanonmax.c` now has
   180 macro-generated functions, one local anonymous struct each: the parent stops (256 ids exhausted), the child
   compiles and prints 18090 (= clang). BUG-214 FIXED row in compiler-bugs.md (wording: "well over a hundred functions").
9. **New regression tests for the reviewer's shapes:** `tests/tlocansz.c` (block-local `sizeof` in an anon struct:
   plain block, nested block, for-init, switch case, bit-field width, two sizes, two functions; expected
   `6 6 7 9 / 20 10 9 / 6` from clang); the typedef-in-block variant is NOT included (parent bug under
   `DCC_BIND_AUDIT=1`, `gaps/S3p3ax2.md`).

`-g` effect, stated plainly (unchanged): the parent emitted `;@dcc-var` records naming struct ids that did not exist yet in
the already-emitted tables for local anon variables; after the merge the surviving entry resolves (`dangling-fixed`).

## Parent bugs seen, NOT fixed

`x06/sh11/x07` wrong "use of undeclared identifier" for `sizeof(x)` inside a local anon struct in a nested block whose
local is in the same block; sh07/sh14 shadow-size miscompiles; block-local typedef anon struct fatal under
`DCC_BIND_AUDIT=1` (S3p3ax2); BUG-215 `(&s)->m` (S3p3ax1). Statement expressions and `__typeof__` unsupported.

---

# Attempt 1 (SUPERSEDED, BLOCKED by hunt review): S3p3a implementation report (option 1 + option 4)

Commit **345dd8ea** on bind/s3p3a (one commit on base 4794cd2c, main has not moved): "Reuse function-local anonymous
struct definitions by source position (S3p3a)". Files: `src/dcc/dcc.h`, `dcc_types.c`, `dcc_ast_classify.c`,
`dcc_mir.c`, `compiler-bugs.md`, `tests/tlocanon.c`, `tests/tanonmax.c`, their two `tests/baselines/*.txt`, two
`tests/perf_baselines.csv` rows (sorted insertions, no existing row touched).

## What changed

- `StructDef.local_anon` (set where `__anon_N` is created with `tag_scope_depth() > 0`, kept across reuse).
- `dcc_types.c` `parse_base_type`, anonymous `{` branch: look up a live `local_anon` entry with the same
  `(definition_generation, definition_pos)`; if the new helper `skip_complete_tag_body()` (the body skip of
  `parse_tag_definition`, extracted, plus: for a `local_anon` entry an inner anonymous aggregate does not stop the skip)
  can skip its body, reuse it, otherwise create a new entry exactly as before. File-scope anonymous aggregates and
  named tags behave as before.
  A body that had errors or names a tag/enum/static_assert is never reused. Without that rule, a re-parse
  appended the members to the surviving entry again (found via `tests/tblfcons.c`, where a first parse sees an unknown
  typedef, and `tests/diagnostics/struct-member-no-progress.c`, `tagin17.c`): duplicate `;@dcc-field` records on a live
  struct. Those shapes keep the base's one-entry-per-parse behaviour.
- Two places depended on the dead duplicates and are now explicit (both marked "conservative, delete when member
  and declared types come from bound types, Track T / S3p7"):
  1. `ast_unique_field_by_name`: a member of a `local_anon` struct counts as two matches (ambiguous).
  2. `mir_note_declared_symbol`: a re-note of a symbol whose type names a `local_anon` struct sets
     `declared_type_unstable` (see "Second dependence" below). `mir_type_names_local_anon()` is the helper.

## Proofs

**1. `ast_unique_field_by_name` premise (parent s3p3a-base, scratch trace `probe/S3p3a/ufntrace.patch`, reverted).**
Every call whose name matches a field of a function-local anon struct logs the total match count and the outcome.
Over tests/, diagnostics, mir-clobber, extended-tests, known-bugs, host, the probes, 118 float and 120 int fuzz
programs, in 5 modes (6455 runs, 2150 calls, 1145 touching a local-anon field): **0 violations, every one ambiguous,
minimum total match count 8** (>= 2 copies at every call, also for the first function of a file, K&R, inline
clones). Targeted probes `pf1..pf5.c`: unique name in a nested block; shared with a named struct; shared with a
file-scope anon struct (for-init); `->` on a call result (not host-valid, `pf4.c`); nested anon + inline + K&R.
The calls are reached when `find_field_def` fails for a block-nested or for-init local anon variable (`u.f`), not
only for `->` on call results.

**2. Second dependence (found while proving G1; the first RG after the ufn flag still failed in `forin11`,
`loop18`, `pf3`, `tfpraw`).** `mir_note_declared_symbol` marks a name `declared_type_unstable` when it is noted with a
different type int. In the base the tags-pass/AST-ident type and the replay symbol type of a nested-block or for-init
local anon variable carried different struct ids, so the flag was set (`pf3` `c#0#0`: flag 1 from the first read).
With one id it stayed 0, the M2 retype repair (`dcc_mir.c` ~13157, `M2.retype_address` 2 vs 6) and the readers in
`dcc_mir_machine_*` and `dcc_mir_spilled_cfg.c` took the stable paths, and frame temps moved (e.g. -10 vs -12).
Premise check in the parent (trace `S3A-NOTE` + `S3A-UNST`, 6455 runs): a name noted again with a different type
ends with flag 1 and a name noted once ends with flag 0 (`tfdf.c`'s top-level-block `ur/ua/ub`: 285 final flag 0,
70 final flag 1, 0 mismatches, 0 re-notes with an equal type). So the emulation "re-note of a local-anon type =
unstable" is exact for every case observed.
(A blanket "local anon type => unstable" would have been wrong for `tfdf.c`; it is a re-note rule.)

**3. G1 (plain MAC/COM byte-identical), committed tree 345dd8ea, `rgsplit` vs s3p3a-base, 1000 files x 5 modes
(plain, -g, -gline, -fstack-check, -fno-narrow), once without and once with `DCC_BIND_AUDIT=1`:** plain, stk and
nonarrow mac/out/err/rc are identical in every file except `tests/tanonmax.c` (parent: "too many structs", the new
test; expected). The `-g`/`-gline` diffs are 72 `mac` diffs in 38 files, identical in both runs (the 71 real ones plus the
`tests/tcapblk.c -gline` err/rc/mac flake, a 120 s timeout under load; recompiled by hand it is identical, resolver `SAME`).

**4. G3 relaxed, resolver `probe/S3p3a/resolve.py`.** It resolves each struct id in `;@dcc-var/global/field` type ints
to (tag, `anon` for `__anon_N`, size, is_union, fields: name, offset, size, ..., resolved type, recursively) and
requires: all other lines identical; the set of canonical structs and the set of canonical field records of the
parent covered by the new ones; the parent->new id map a function. Over the 38 files with a `-g`/`-gline` diff in
the RG run (76 compiles; 69 OK, 7 byte-identical after all, incl. the tcapblk flake) and the 23 probes: **every one OK, 0 MERGE** (one new id never covers two live parent ids), e.g. `loop18`
structs 16->2, fields 32->4; `tlocanon` 6->4 / 12->8. The diffs are: dead duplicate `;@dcc-struct` and
`;@dcc-field` records removed, struct ids renumbered. One effect beyond renumbering, stated plainly: `emit_debug_types_once`
writes the struct/field tables at the first global/function emit, before the real pass creates its entries, so in the
parent a `;@dcc-var`/`;@dcc-global` of a local anon variable named a struct id that did not exist in the emitted
table (dangling, `?bad` in the resolver). With reuse the scan-pass entry is the one the variable names, so the id
resolves (`dangling-fixed` count in the resolver output, 16 of the 37 `-g` files in the RG diff set); the resolver accepts it
when the same canonical shape existed in the parent table (as a dead copy). Both-dangling compares equal. Later
functions' local anon structs stay dangling in both builds (a `-g` metadata gap that predates this batch).
No test, script or doc pins `__anon_` names or `;@dcc-struct` text; `src/m80c/m80c.c` and the debug host only read the
records. Debugger host tests (`ctest` of `src/dcc_debug_host`, 10/10) and MIR host tests (7/7) pass; no fixture names
a struct.

**5. MAX_STRUCTS.** `tests/tanonmax.c` (90 functions, macro-generated, one local anonymous struct each, 884 bytes): the
parent stops with `dcc: fatal: too many structs`, the child compiles and prints 4995, equal to clang ASan/UBSan
(`chk.sh` peep and nopeep SAME). Logged as BUG-214 (FIXED) in the compiler-bugs.md regression table.
`tests/tlocanon.c`: macro twice, nested, anonymous members, for-init, loops, inline callee, unique names, names shared
with a named struct, with a file-scope anon struct, float union pun, K&R; host-valid (clang), peep/nopeep SAME with
the parent's MAC byte-identical (plain, stk, nonarrow), `-g`/`-gline` resolver OK.

**6. Gates on 345dd8ea.** `gate-auto full` (focus tblfcons,tblkdtag,tfdf,tfpraw,tanonagg,tstruct,tunion,tlocanon,
tanonmax; the template's `tstructs`/`tanonstr` do not exist): PASS (build, unit, diagnostics, known-bugs, diff-check,
perf-rows, focus, runall stack/nostack). Perf: two appended rows, no existing row changed. Deadcode 103 (<= 103), nothing
orphaned. Fuzz (`fuzzsplit BLK1 BLK2 FLT FRONT`) PASS: BLK1 160 ok + 1 INVALID + 39 limit-only, BLK2 171 + 29, FLT
118 + 2 INVALID, FRONT 34 ok; equal to the parent tallies. 238 fuzz-style programs (118 float, 120 int) compare
plain/-g/-gline identical.

## Surprises / for the orchestrator

- The dead duplicates were load-bearing twice (ufn and `declared_type_unstable`), not once; both are now an explicit
  flag. Delete both with the Track T / S3p7 bound-type work.
- Pre-existing, not fixed (gaps file `~/dcc-plan/gaps/S3p3ax1.md`, proposed BUG-215): `(&s)->m` with `s` a function-local
  anonymous struct is rejected with "MIR emission is required" (named structs compile). It is the same ambiguity: with no
  bound struct for the operand, the member lookup falls back to `ast_unique_field_by_name`, which has answered
  "ambiguous" for local anon members since before this batch.
- `tests/diagnostics/struct-member-no-progress.c` and the parse-error shapes keep one entry per parse; no change in
  diagnostics output.

