# S3-design-r5: one set of bound declarations for every build of a function

Design worker, scratch tree `/home/dave/dcc-wt/d-r5` (main `d22955a0` + uncommitted stats-only `DCC_D5=1` tracing,
saved as `probe/D-r5/d5.patch`, 279 lines; outputs byte-identical with/without tracing on 307 files).
Drivers: `probe/D-r5/run.py`, `run2.py`; results `res60.txt`, `res300.txt`, `res2.txt`.
Sample: 307 files (300 evenly spaced `tests/*.c` + the 8 focus apps), 2217 functions. Counts are from the real compiler
run once per file (no repeated scratch rebuilds), so they are not inflated like the T1 read-event counts.

## 0. Answer in five lines

1. The fix for "scans and bound build disagree" is ordering, not a table: a **producer pass must run first and finish
   the whole function** before any consumer. D (re-bind per arena) fails only for consumers that run before their producer.
2. Recommendation: **A\*, a whole-function position-keyed declaration pre-pass** (bound build with narrowing OFF = DECLARED
   types, records kept for the whole function), consumed everywhere through `decl_lookup(name, token_pos)`; narrowing becomes a
   phase-2 analysis over those records. Delete scan 2 first (proved output-neutral modulo label numbers). B is the end state
   after S6 and is NOT started now. C is no-go. D is kept only for the real arena (it already is).
3. Measured: declarations are already stable across scan 1 / scan 2 / real (3136 keyed declarators: 0 missing, 0 attribute
   disagreement except the per-pass tag-index drift of local struct tags); scan 2 changes nothing except label numbers.
4. Measured residue (distinct idents, de-duplicated by file/function/position): real arena only **71 of 9321** guessed idents;
   the rest are narrowing scratch (5619 for-counter), inline arena (4684) and scans (1316). The S2e8b..S2e12 families are tiny
   next to the other arenas, so the flip must be arena-complete, not residue-complete.
5. The "prototype arena" is not an AST build arena (see inventory row 12); remove it from the T-premise.

## 1. Inventory of every re-parse / replay / scratch build (per function, `src/dcc` at d22955a0)

Counts are measured: events and distinct (file,fn,pos,name) idents over 307 files. "guess" = `n->sym==NULL` or `hidden_sym`
set, with no `decl_id`.

| # | Build (file:line, approx) | Input / arena | Feeds | p_primary / decl path | How it skips decls | Per function (measured) | Ident events / distinct |
|---|---|---|---|---|---|---|---|
| 1 | `record_inline_function_if_simple` dcc_func.c ~594 (build ~660); `record_narrow_return_expr_if_simple` ~866 | whole body, `g_ast_inline_arena`, `ast_build_stmt`, only params in `locals[]` | `s->inline_*`, `narrow_return_expr`, byte_predicate, auto byte; cloned into the real AST by `clone_inline_expr` (dcc_ast_capture.c ~540/613, dcc_mir.c ~1958) | full `p_primary`; nested `AST_DECL` = token span, unbound | no binding at all: every later local is a guess | 512 narr_ret + 52 inline bodies in 2217 fns (only eligible shapes) | 11512 / 11490 |
| 2 | `try_scan_inline_local_decl` ~399 (build ~431) | `int x = <expr>;` leading local, same arena | inline admission | `p_assign` via `ast_build_expr` | n/a (declarator hand-scanned) | 3 | in row 1 |
| 3 | `scan_function_body_ident_counts` ~1258 | token walk, no arena | `local_name_address_taken`, use counts | none (tokens) | token heuristics | 1 | 0 |
| 4 | **scan 1** `scan_function_body` ~2987, called ~3715 | live: function-scope decls via `scan_local_decl_after_type` -> `decl_resolve_declarator(LIVE, SCAN)`; every `{`/for/while/do/if/switch via `ast_scan_for_stmt` (dcc_ast_stmt_meta.c:200, scan_mode 2, unbound `ast_build_stmt`, arena reset) | **frame size** (`current_local_bytes`, `max_function_local_bytes`), `has_call`, `has_vla`, `begin_function_mir(name, bytes)` | `p_primary`; nested decl spans replayed by `ast_scan_decl_span` (ctx scandecl) installing locals and `#dmq/#licm` temps | function scope: live install; nested: build first, replay after (guess during build) | 1 | scan 34152 events / 17076 distinct (both scans) |
| 5 | **scan 2** same, ~3741 | same | nothing: `current_local_bytes` already taken; scan1==scan2 frame in 2217/2217; no-scan2 output differs in 3/307 files and **0** lines after normalising `L<n>` labels | same | same | 1 | in row 4 |
| 6 | frame/for state reset ~3750-3775 | counters | codegen lines up with scans | n/a | n/a | 1 | 0 |
| 7 | narrowing arrays: `try_narrow_local_int_array` ~2768 | rest of the block forward, `narrow_scratch_arena`, `narrow_build_speculative_scope` ~2552 + `spec_parse_save/restore` | `narrow_kind=1` (int[] -> unsigned char[]) | `ast_build_stmt` unbound | later decls at that level skipped lexically (`narrow_skip_declaration_statement` bails on `=`), nested spans token-only | 80 builds | 3127 / 822 |
| 8 | narrowing scalars `try_narrow_register_scalar` ~2862 | same, scalar scratch arena | `narrow_kind=2` | same | same | 30 | 231 / 65 |
| 9 | narrowing for-counters `try_narrow_for_counter` ~2910 | same, for scratch arena | `narrow_kind=3` | same | same | 2945 | **108773 / 13765** |
| 10 | initializer builds `ast_capture_initializer_expr` etc. dcc_ast_capture.c 34/91/114/182, dcc_decl.c ~1257, dcc_ast_metadata.c:55; `ast_capture_struct_value_element` trial build+rewind | expression, `g_ast_init_arena`, `ast_build_assign_expr` | initializer MIR (`mir_lower_expr` called directly, dcc_mir.c ~7610) | `p_assign` | none: runs at replay when locals are live | 1863 builds (all in the real pass) | 1479 / 1037 |
| 11 | **real build** `process_compound` (dcc_stmt.c:33) -> `ast_bind_function_begin` -> `ast_process_statement` -> `ast_build_stmt_bound` (dcc_ast_bind_audit.c ~280) -> `ast_stmt_supported` gate (replays spans, scan_mode 1) -> `mir_capture_stmt` -> metadata walk (replay sm 0) | `g_ast_arena`, bound | everything emitted | `p_primary`; nested spans bound by `ast_decl_span_bind` dcc_ast_build.c ~3037 | spans bound in order, initializers lexically skipped | 1 per statement + gate | 33737 / 33737 (only 71 distinct guessed) |
| 12 | `capture_funcptr_prototype` dcc_func.c ~1627 | static `AstArena` used as a **pool of `struct Sym` snapshots**, never reset | funcptr prototypes | none: no idents | n/a | per funcptr decl | 0 |
| 13 | token peeks `peek_simple_unary_type` dcc_expr.c:1168 (called from `p_binary` dcc_ast_build.c ~1468), `peek_cast_type`/`starts_type` look-aheads | tokens, `find_sym` by name | `node->peek_type` (arithmetic-conversion branch) | token level | n/a | one per binary op | n/a |

Bound / guessed split by distinct ident (9321 guessed-unbound idents; one ident can sit in several arenas):

| Arena where guessed | distinct | only this arena | Notes |
|---|---|---|---|
| narrowing for-counter (row 9) | 5619 | 3596 | scratch only, but decides `narrow_kind` |
| inline arena (rows 1-2) | 4684 | 2560 | cloned into real AST: guesses leak into emitted code |
| scan arenas (rows 4-5) | 1316 | 513 | feed frame size via temp reservation |
| narrowing array / scalar | 340 / 41 | 175 / 0 | |
| initializer arena (row 10) | 22 | 22 | S2e10 |
| **real bound arena (row 11)** | **71** | 10 | S2e8b/S2e10/S2e11/S2e12 residue |

Caveat: `sym==NULL` also covers legitimately undeclared names (implicit function calls); numbers are an upper bound.

Narrowing multiplicity (`run2.py`): narrowing builds happen **once per pass per declarator**: 907 of 949 sites are built 3x
(scan 1, scan 2, real), 41 are built 7x (nested decls reached by bind + gate replay + capture replay). A pre-pass reduces this
to once per declarator.

Ordering today, per function: inline recording (1-2) -> ident counts (3) -> scan 1 (4) -> scan 2 (5) -> real build (11), with
narrowing (7-9) re-entered from `decl_resolve_declarator` in EVERY pass (scan, bind, replay, capture) and initializers (10)
only in the real pass. Records exist only from row 11 on, and only for statements already built.

## 2. Options

### A. Declaration pre-pass producing a position-keyed table

What it must be to work (A\*): not a token scan. A token walk cannot find declarations (statement start after `:` vs the
conditional operator, `T *x` vs a product, typedef scoping), which is why the existing scan uses a real statement parse. The usable
pre-pass is **a bound statement walk of the whole function with narrowing disabled**: `ast_build_stmt_bound` over each top-level
statement (arena reset per statement, as `ast_scan_for_stmt` does), function-scope declarations handled as scan 1 does
(typedef/tag/enum installs with the same save/restore of `nlocals`, `nenum_consts`, `local_size`), records **retained for the whole
function** in a table keyed by declaration token position with visible range `[decl_end_pos, scope_end_pos)`.
Lookup is a pure function of position: `decl_lookup(name, pos)` = innermost record with `decl_end <= pos < scope_end`. No
scope-stack replay is needed, so every arena (scan, narrowing, inline, initializer, peek) can ask it.

- Why ordering now works: producer runs first over the whole function; narrowing (the only forward consumer) becomes phase 2,
  reading declared types of all declarations and STORAGE types of earlier ones (section 4). Inline recording (row 1) must move
  after the pre-pass (params are already in `locals[]` at function start, so the pre-pass can run there).
- Replaces `ast_block_decls`/`DeclBinding`/`ast_decl_span_declares_name` (T8 deletion target): yes. Callers: dcc_ast_build.c
  910/1047/1085/1111 (`ast_block_decl_hides`), 3202; dcc_ast_sizeof.c 99/116/875; dcc_mir.c ~5885. A position lookup answers "does a
  block declaration hide `name` at this ident" exactly (record exists with this name and `decl_end <= n->pos < scope_end`).
- Evidence it is feasible: the declaration sequence is identical across passes (section 5 data): scan1-vs-scan2 3136/3136 agree on
  keyed attributes except tag index; scan2-vs-real 3126 agree, 1 dead-code only-in-scan (`tdead:dd_decl:y`, declaration in a
  statement the real pass never replays), 9 `bytes` differences all const-folded locals (scan keeps `bytes`, real zeroes),
  bind-vs-replay 643 agree, 1 bind-only (same dead code), 1 replay-only (`tfpraw:main:u`, a barrier span).
- Hard invariants: (i) tag identity: local struct tags get a new tag index every pass (type 384/640/896/1152, +256 per pass,
  26 declarators in 307 files); records must carry a pass-independent tag identity (declaration position) or the tag table must make
  redefinition at the same position idempotent; (ii) the pre-pass mutates typedef/tag/enum tables (S2e8b barriers) and must restore
  them exactly like scan 1; (iii) unsized arrays (`int a[] = {...}`) need the initializer count at pre-pass time; (iv) static
  declarators are not position-keyed today (`decl_resolve_static_declarator` has no pos): add `pos` to `LocalDeclResult`.
- Cost: one extra bound walk per function, paid for by deleting scan 2 (an equally expensive walk). Net build count unchanged.
- **GO**, as the main line.

### B. Collapse scans; build once, analyse the bound AST

End state, NOT now. What must be true first:
- frame size must be known when `begin_function_mir(name, current_local_bytes)` runs (dcc_func.c ~3790); it is the same pass
  that emits the prologue. Either defer prologue emission (buffering exists: `static_inline_body_can_be_buffered`) or keep one
  analysis walk before emission. The scan feeds frame size with: locals, narrowing result, `#dmq/#dmr/#licm/#itmp/#modfill`
  temps created by build/lowering (dcc_ast_stmt_meta.c replay), compound-literal temps, struct-return member temps
  (`scan_reserve_struct_return_member_temp`), `has_call/has_vla`.
- the AST must be persistent for the whole function (today `g_ast_arena` is reset per statement; each statement is lowered
  immediately), and initializers must be built at bind time (S6), otherwise initializer idents (row 10) cannot be in the tree.
- narrowing's forward parse IS fundamentally needed as an analysis: whether `i` can be `unsigned char` depends on every later use
  (`narrow_*_is_byte_safe`, dcc_array_narrow.c). Over a bound AST it becomes a walk that does not parse; it needs no
  re-parse but still needs the full function first. That is exactly what A\* phase 2 provides, so A\* is B's precondition.
- **NO-GO now, GO later** (after S3p6, S6). Do not collapse scan 1 before frame offsets are provable by a shadow.

### C. Consume the previous successful build's records

- Scan 1 and the inline/narrowing parses run before any record exists; the real build is statement-incremental, so at statement k
  records exist only for 1..k-1 and narrowing of a declaration needs k+1..n. Records are freed at `ast_bind_function_begin`
  (dcc_stmt.c:44) and the gate/dead-code paths use their own subset (`tdead` bind-only record).
- The only usable pairing is scan 2 <- scan 1, and scan 2 is deletable (0 output lines). **NO-GO** as an architecture.

### D. Re-run the binder per arena on the replayed token stream

Precise ordering problems (why the reviewer was right, and when it is fine):
1. For scan arenas it is feasible and ordering-safe: live table state in the scan equals the real pass (function-scope locals are
   live in both). But scan 1 is the producer for frame-size temps; if it consumes its own table the build for statement k+1's
   declarations arrives after the build of statement k's idents (spans are built before replay), so it would need the very bind-in-order
   machinery row 11 has: i.e. D = a second implementation of row 11 in each arena. Records are per-arena, so
   agreement between arenas is never checked, only re-derived.
2. For narrowing it is wrong by construction: `narrow_build_speculative_scope` skips LATER declarations lexically, so identifiers
   that refer to them cannot be bound by an in-order binder; running the binder inside the scratch parse would call
   `decl_resolve_declarator(BIND)` for each nested declaration, which again runs narrowing (nested forward parses, each binder
   run repeats it: 3x to 7x multiplicity grows with nesting depth, quadratic in block size).
3. Records produced late arrive too late: scans run BEFORE the bound build and the bound build's records are created as each
   statement is built; a scan cannot read what the bound build has not yet made.
4. Each arena re-derives declared type, so declared/storage type and tag identity (per-pass tag index) diverge between arenas
   with no check.
**NO-GO** except for the real arena (already D).

### Combination recommended

A\* then B-lite: S3p1 (shadow counters), S3p2 (delete scan 2), S3p3..S3p5 (pre-pass, shadow, consumers), flip arena by arena,
delete the guess. B (collapse scan 1, persistent AST, no re-parse) only after S6. NOT to do: a pointer-keyed `find_sym`
interception (T1 scratch flip; unsound as final design), a token-only pre-pass, enabling the current binder inside the scan arena as
it stands, keeping `hidden_sym` semantics in new code, deleting scan 1 before offsets are shadow-proven.

## 3. Batch plan (every step output-neutral unless marked)

Notation: PI = pure identity (counters / dead data, byte-identical by construction), OC = output may change (explicit gate),
sizes in changed lines. All batches run the normal batch gate; "shadow" = a `DCC_BIND_STATS`-style counter that asserts agreement
without changing a decision.

| # | Batch | Scope / files | Stays output-identical because | Proof | Deletes | Size / risk | Deps | Kind |
|---|---|---|---|---|---|---|---|---|
| S3p0 | Repair `unsigned << long` shift width (T1 p4 SEM-REG, M6) | dcc_mir.c shift lowering | separate defect fix, own gate, not mixed with identity batches | targeted RG + test of the failing case | one M6 repair | S, low | none | **OC** (separate) |
| S3p1 | Arena census + shadow infrastructure | promote the `D5` patch to `bind_stat` counters: per-arena builds, ident reads, guessed vs bound; declarator-sequence log keyed by pos | stderr/stat only | RG identity; `res300.txt` reproduced | n/a | S (~150), none | none | PI |
| S3p2 | Delete scan 2 | dcc_func.c ~3741 call, `nulabels` reset, `g_d5` nothing | scan 2 changes only label numbers (3/307 files, 0 diff after `L<n>` normalisation) | RG on label-normalised compare first; then decide whether label renumbering is accepted as the output delta | scan 2 (a full walk, ~half of scan cost) | XS, low | S3p1 | PI modulo labels (label renumber only: flag) |
| S3p3 | Position-keyed record table (data only) | add `pos`, `decl_end`, `scope_end`, `declared_type`, `storage_type`, `narrow_kind`, `tag_pos` to `AstBoundDecl`/`LocalDeclResult`; `pos` for static declarators; new `decl_lookup(name,pos)` unused | unused | build + RG | none | M (~250), low | S3p1 | PI |
| S3p4 | Pre-pass producer + shadow | `decl_prepass()` before inline recording: bound walk, narrowing OFF, records retained; compare every scan/replay/bind declarator against the table (name, pos, declared type, bytes, tag id) | table not read by anything | counter must read 0 mismatches over tests/ (known: tag-index drift, const-fold bytes, dead-code only-in-scan, barrier replay-only); RG identity | none | L (~600), medium: typedef/tag/enum restore, unsized arrays | S3p3 | PI |
| S3p5 | Tag identity idempotent per declaration position | tag table: redefinition at the same pos reuses the index; records store `tag_pos` | all passes already produce the same layout; index values only | shadow: 26 drift cases vanish; RG identity (verify no index leaks into output) | per-pass tag duplication | M, medium (unknown: leaks of tag index; experiment §5.2) | S3p4 | PI (output compare required) |
| S3p6 | Narrowing as phase 2 over the table | `narrow_build_speculative_scope` stops lexical skipping: later declarations resolve through `decl_lookup`; decisions made once per declarator in the pre-pass and stored as `narrow_kind` + storage type; the three scratch arenas keep running as a SHADOW (decision must equal the stored one) | decisions identical (shadow asserts), consumers still use old path | shadow count 0 mismatches incl. the narrowed-earlier-sym order dependence; RG identity | after flip: the three scratch parses re-run per pass (3x/7x), `narrow_skip_declaration_statement` | L (~500), **high**: narrowing is order dependent | S3p4 | PI with shadow, then flip = output-identical if shadow clean |
| S3p7 | Read flip, arena by arena | each arena reads `decl_lookup` instead of `find_sym`/`hidden_sym`: (a) real arena residue, (b) scan arenas, (c) narrowing arenas, (d) inline arena + clone (inline recording after pre-pass), (e) initializer arena, (f) 6 direct readers | node identity (`n->decl_id`, record pointer), not pointer-keyed `find_sym` interception; declared type separate from storage type | per arena: shadow `read==record` counter 0 diffs, then RG identity; order (d) last: clone leaks guesses into real AST | `deferred_types`, `ast_types_deferred`, `sz_deferred_ident_type`, `hidden_sym` (dcc_ast_build.c ~125/911, dcc_mir.c 1719/1797/2832), `ast_block_decls`/`DeclBinding`/`ast_decl_span_declares_name` | L split in 6 sub-batches, high at (d) | S3p4..6 | PI each if shadow clean; any non-zero diff = OC fixed in its own batch |
| S3p8 | Peeks | `peek_simple_unary_type` replaced by the type of the already built RHS node (build rhs first); `starts_type` stays token level | the peek equals `rhs->type` when idents are bound (shadow counter) | shadow + RG | `peek_simple_unary_type`, `node->peek_type` | M, medium | S3p7a | PI with shadow |
| S3p9 | Collapse scan 1 (end state B) | frame layout as analysis over the bound AST | exact offsets proven by a shadow comparison before removing scan 1 | per-function frame-offset equality over tests/ | scan 1, `ast_scan_for_stmt`, scan_mode 2 | XL, high | S6 (initializers built at bind), persistent AST | PI if offsets equal |

Order: S3p0 and S3p1 any time; S3p2 before S3p4 (so the extra walk is paid for); S3p3 -> S3p4 -> S3p5 -> S3p6 -> S3p7a..f -> S3p8 -> S3p9.
Total through S3p8: ~1900 lines of change, deleting the whole guess layer (30 `deferred_types` family sites, `hidden_sym`,
`DeclBinding`).

### Table: p_primary / declaration paths that must change together (S3p7)

| Path | What changes |
|---|---|
| `p_primary` TOK_ID, dcc_ast_build.c ~905-940 | set `n->sym`/`n->type` from `decl_lookup(name, n->pos)`; remove `find_sym`-then-`hidden_sym` branch; `n->decl_id` already set by `ast_bind_lookup_ident` (dcc_ast_bind_audit.c:543) |
| `ast_block_decl_hides` and callers (dcc_ast_build.c 910/1047/1085/1111, 3202, 3229) | replaced by the same lookup result |
| `ast_build_decl_span` ~2108, `ast_block_decls` / `ast_block_enum_*` ~2640 | table becomes the pre-pass record table |
| `ast_decl_span_bind` ~3037 and `ast_replay_decl_span` ~2557, `ast_scan_decl_span` | consume the record instead of re-running `decl_resolve_declarator`; install by id (publish) |
| `decl_resolve_declarator` dcc_declarator.c ~410-520 | narrowing look-aheads and `local_name_used_ahead` run once (pre-pass), later modes read the record; `declared_type` saved before narrowing (line ~424) |
| `decl_install_local`, `decl_fill_sym_view` ~688 | view built from record (offset, name, vla offset, link name were missing in the T1 view) |
| `narrow_build_speculative_scope` dcc_func.c ~2552 | no lexical skip; shadow then delete |
| `scan_function_body` ~2987, `ast_scan_for_stmt` | read records; later deleted (S3p9) |
| inline recording dcc_func.c ~594/~866/~399 and `clone_inline_expr` dcc_ast_capture.c ~540/613, dcc_mir.c ~1958 | run after pre-pass; clone carries `decl_id` |
| initializer capture dcc_ast_capture.c 34/91/114/182, dcc_decl.c ~1257, `mir_lower_expr` direct call dcc_mir.c ~7610 | read records by position; lowering must resolve by node identity, not name |
| `peek_simple_unary_type` dcc_expr.c:1168, `p_binary` ~1468 | S3p8 |

### The 6 direct readers the flip did not intercept, and `hidden_sym`

| Reader | Today | Replaced by |
|---|---|---|
| dcc_ast_capture.c:288 (`ast_expr_is_simple...`) | `find_local(n->sval)`, `local_name_address_taken_in_function(name)` | record of `n->decl_id` + `address_taken` flag in record (flag filled in pre-pass from the ident-count scan, row 3) |
| dcc_ast_sizeof.c:275 (`sz_ident_is_counter`) | `find_local(n->sval) == loop->sym` pointer identity | compare `decl_id` of the ident with the loop counter record |
| dcc_ast_sizeof.c:912 (for-init folding) | `find_local(name)` after `sz_noted_decl_declares(name)` | record lookup; `sz_noted_decls` disappears (same table as `ast_block_decls`) |
| dcc_mir.c:1963 (inline clone boolean) | `find_local(src->sval) != NULL || local_name_declared_in_function` | `decl_id` of the cloned ident; a callee-global ident has no record, so the test is "decl_id == 0 and callee global" |
| dcc_mir.c:2063 | same clone family | same |
| dcc_array_narrow.c:1049 | `find_local(deps[j])` for narrowing dependencies | record lookup at the dependency's position (phase 2) |

`hidden_sym` (set dcc_ast_build.c ~911, read ~127; dcc_mir.c 1719/1797/2832; `dcc_ast.c:119`) is "the outer symbol this ident
would resolve to if a deferred declaration did not hide it". After A\* the question disappears: the ident has `decl_id`, and if a
block declaration hides the global, its record is the lookup result and the global is never consulted. Replacement = `n->decl_id` (+
`n->bound_global` flag already exists, dcc_mir.c:1958). `mir_ident_symbol` resolves by node identity first, then by name only for
node-less callers (initializer replay), which disappear at S3p7e.

## 4. Declared type vs storage type

Findings: `decl_resolve_declarator` (dcc_declarator.c ~424) rewrites `type = (type & ~15) | TYPE_CHAR | TYPE_UNSIGNED` after the
narrowing look-aheads and records `r->narrow_kind` (1 array, 2 scalar, 3 counter); `Sym->type` thereafter is the storage type.
Consumers of `n->type` today mix both: sizeof/promotions need the DECLARED type (`int`), MIR needs STORAGE (unsigned char).

Design:
- record fields: `declared_type` (what C says), `storage_type` (what the frame holds), `narrow_kind` (0..3), `narrow_decl_pos`
  (so a shadow can find the deciding parse).
- `n->type` of an ident is always `declared_type` (C semantics, usual conversions, sizeof); the MIR load/store width comes from the
  record's `storage_type`. Today `n->type` for narrowed names is storage for earlier declarations and declared for later (guessed)
  ones: the T1 flip's `view` conflated them. The split is therefore a real, observable change unless narrowing sees the same thing
  it sees now.
- narrowing phase 2 order rule (required for neutrality): while deciding declaration k it must read **storage** for declarations before
  k (what `find_local` returns now) and **declared** for declarations after k (what the lexical skip + guess gives now). Encode as
  `type_at(record, deciding_pos)`; shadow counts how often a decision reads a narrowed earlier record (unknown rate: experiment §5.1).
- `declared_type` for `int a[N]` arrays, enum consts folded into `bytes`, bit-fields, VLAs, funcptr/rows (S2e12) comes from the same
  declarator parse; identity of tag types through `tag_pos`.
- Long names (S2e11): records keep the full source name (not clipped to 31); lookup uses the full spelling; only the emitted symbol
  uses the 31-char clip.

## 5. Unknowns and the experiment that resolves each

| # | Unknown | Experiment |
|---|---|---|
| 5.1 | does narrowing read narrowed earlier locals, i.e. is the storage/declared order rule observable? | counter in `narrow_*_is_byte_safe`: reads of `Sym` with `narrow_kind!=0` whose decl pos < deciding pos; run over tests/ (S3p1) |
| 5.2 | do tag index values leak into output (needed for S3p5)? | scratch: reuse tag index per declaration pos, compare outputs over 307 files |
| 5.3 | initializer count for unsized arrays and `sizeof` in array dims inside the pre-pass | shadow counters for `arrlen` from init (decl_parse_declarator), 0 mismatches vs real |
| 5.4 | is `tok_start_pos` unique per function across `#include` files? | add `file` to key and count collisions; ours was 0 mismatches in 307 files but untested with included function bodies |
| 5.5 | cost of the pre-pass on the largest functions | time `res300` driver per file; budget: scan 2 deleted, so net zero |
| 5.6 | static locals (pos 0 in this experiment) agree across passes? | add `pos` to `decl_resolve_static_declarator` (S3p3) and rerun the shadow |
| 5.7 | which of the 71 real-arena residue idents are genuine implicit calls | classify by `enum`/function flag in `D5I` log |
| 5.8 | the 3 scan-2 files differ only in label numbers; RG normalises? | check how RG compares labels; otherwise S3p2 is cosmetic-OC |

## 6. Interaction with the residue families and S4a

| Family | Under A\* |
|---|---|
| S2e8b (anonymous / multi-tag / typedef / `static_assert` barriers) | the pre-pass walks them with the scan's live install + restore, so barrier spans get records too (`bind_state=2` disappears). Needs S3p5 (tag identity per position) first; easier, not obsolete |
| S2e10 (initializer-built idents) | initializer arena reads records by position after S3p7e; 22 distinct idents in 307 files. Obsolete as a separate family, becomes sub-batch S3p7e. Full removal of the lexical initializer skip waits for S6 |
| S2e11 (long statics 51-62 chars) | records hold the full name; lookup by full spelling; trivially solved by S3p3 (`name[]` size, not 31) |
| S2e12 (funcptr/row/field collision) | declared type from the pre-pass declarator parse including `capture_funcptr_prototype` snapshots; the Sym pool lifetime must be made function-scoped. Easier, but needs its own batch |
| S4a (identity-only decl ids / audit) | the pre-pass does not require S4a to be complete: it adds `pos`/ranges to the same records. S4a0 stage 2+ should add `pos` to the record before anything else; the position key makes the `legacy_barrier`/`bind_state` states unnecessary |
| T8 (`ast_block_decls`/`DeclBinding` deletion) | replaced by the pre-pass table (S3p7) |
| S6 (initializers at bind) | the prerequisite of B (S3p9) |

Must come first: S3p1, S3p3, S3p5 (tags), then the pre-pass. S2e8b is the first residue family to solve (it needs S3p5);
S2e10/S2e11 are absorbed; S2e12 after S3p7a.

## 7. Go / no-go summary

| Option | Verdict | Reason |
|---|---|---|
| A (position-keyed whole-function declaration pre-pass, as A\*) | **GO, recommended** | producer-first ordering; one declarator parse; stable across passes (3136 keyed agreements); replaces `ast_block_decls`; makes narrowing a phase-2 analysis |
| B (collapse scans) | NO-GO now, GO as end state | needs persistent AST, S6, frame temps replayed; A\* phase 2 is its precondition |
| C (previous build's records) | NO-GO | nothing precedes scan 1 / narrowing; records are statement-incremental; scan 2 is deletable instead |
| D (re-bind per arena) | NO-GO except the real arena | ordering for narrowing, recursion and per-arena divergence |
| T1 pointer-keyed `find_sym` interception | NO-GO as final design | unsound identity; reaches 9% of events |
