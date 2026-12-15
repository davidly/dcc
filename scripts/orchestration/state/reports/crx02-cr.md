VERDICT: BLOCKING

# crx02 hunting review: `bind/crx02` a4607603 (parent bd3c90ed)

Scratch and reproducers: `/home/dave/dcc-plan/probe/crx02/cr/` (all paths below are relative to it).
My worktree `/home/dave/dcc-wt/cr-crx02` is detached at a4607603, built, `git status` clean (all temporary instrumentation reverted and rebuilt).
Output of the `chk.sh` oracle (`REPO=<tree> sh /home/dave/dcc-plan/bin/chk.sh f.c peep|nopeep`) is clang ASan/UBSan; `<` = clang, `>` = dcc.

## Findings

### 1. BLOCKING (REGRESSION, wrong code): renamed body-level local is merged with a later same-name nested-block local

The fix gives a body-level local the name `x#b0#0`. MIR lowering then lets the nested block's `x#b1#0` take over the SAME MIR object, so after the nested block the outer `x` reads the nested value.

Minimal reproducer `m4/a1.c` (also `m2/rg1.c`):

```c
int32_t x = 77;
static int32_t t(int32_t q) {
    q += (int32_t)sizeof x;          /* the file-scope x */
    int32_t x = q + 1; q += x;       /* body-level local, renamed x#b0#0 */
    { int32_t x; x = 2; q += x; }    /* nested block, x#b1#0 */
    q += x;                          /* must read the body-level x */
    return q; }
main: printf("%ld\n", (long)t(1));
```

clang = 19, parent = 19 (correct), **head = 15** (peep and nopeep). The head `.mac` folds the final read to the constant 2.

Same family: `m4/a6.c` (nested `x; x = q;`: want 28, head 33), `m4/b1.c`, `m4/b2.c`, `corpus7/g52550.c` (function-pointer global). `m4/a8.c` (early plain read) is DIFF-WRONG: want 238, parent 7, head 161.
Passing controls: nested local with initialiser and no later store (`m4/a2.c`), int16 nested (`m4/a4.c`, `m4/a5.c`), different nested name (`m4/a7.c`), outer store after the block (`m4/a9.c`).

Counted: `corpus7` (1590 pattern programs derived from programs where parent and head were both right): oraclesplit run `crx02cr-o5` gives OK 1501, **REGRESSION 89 files (178 rows)**. Every one has a nested same-name int32/int local that is stored to after its declaration.

Root cause (traced with temporary instrumentation, reverted): `mir_find_object` (`src/dcc/dcc_mir.c` ~1427-1480). Its same-stem fallback hands a `#b` name the object of any other `#b` object with the same stem, type and storage when `find_local(candidate) == NULL && !mir_object_bound_elsewhere(...)`. Before the fix a body-level local was never `#b`-named, so it could not be a candidate. During MIR lowering the body-level local is not in the live symbol table, so `find_local("x#b0#0")` is NULL and the guard does not protect it. Trace on `m11/i5.c`: `STEM g1#b1#0 takes object 1 (g1#b0#0) bound=g1#b0#0 find_local(cand)=(nil) find_local(bound)=(nil)`; the MIR dump shows the store to `g1#b0#0` and the store to `g1#b1#0` both with `obj=1`. `mir_note_declared_alias` records no alias for the body-level rename (only for the nested one), so nothing separates them afterwards.

Suggested fix: make the stem-match refuse objects whose declaration encloses the requesting declaration (use the declaration ranges, not `find_local`), or give body-level renames a name that the stem match cannot capture; add the nested-store shape to `tests/tuseb4dl.c`.

### 2. BLOCKING (REGRESSION, wrong code, and `.mac` change WITHOUT the pattern): the rename fires although no earlier use exists

`note_outer_use` is called from `p_primary` for every identifier that resolves to a file-scope symbol while the GEN pass builds the AST. That includes uses that FOLLOW a later same-name local, because the block's statements are AST-built before the later declaration is replayed and `ast_block_decl_hides` does not hide them. So `outer_use_before_decl` is true although no use precedes the declarator.

Trace (temporary `RENAME?`/`STAMP` prints, reverted) on `m11/i5.c`: `RENAME? z`, then `STAMP g1` at three positions AFTER `int g1;`, then `RENAME? g1 depth=1 outer=1`. With the declaration first in the body (`m11/i6.c`, `m9/f2.c`) the rename comes before the stamps and nothing happens. The trigger is a function in which a local declaration precedes a second local that hides a file-scope name.

Minimal wrong-code reproducer `m11/i5.c`, no use of a file-scope name before a same-name later declaration (patdet = NOPAT, verified by hand):

```c
int g1 = 4;
int t(int q) { int z; int g1; g1 = 3; q += g1;
    { int g1; g1 = 2; q += g1; }
    q += g1 * 100; return q; }
```

clang = 306, parent = 306, **head = 206** (peep and nopeep). More: `m10/h3.c`, `m10/h4.c` (int16/int), `m11/i3.c`, `m11/i4.c`, `m12/j5.c` (nested `int g1; g1 = q; q += g1;`: want 318, head 918). Same as finding 1 once the spurious rename exists.

`.mac` changes without the pattern (BLOCKING by the verdict rule, no wrong output): `m5/b4.c` (two counters `int g0; for(g0..); int g1; for(g1..)` over `int16_t` globals: the head loses the byte-narrowed counter and emits a 16-bit compare, 19 diff lines; `narrow_for_counter` receives the renamed name), `m7/d1.c`, `m7/d2.c`, `m7/d7.c`, `m9/f6.c`, `m9/f7.c`, `m9/f8.c`. Single-counter variants (`m5/b1`-`b3`, `m7/d3`-`d6`) are identical. In rgsplit the patdet heuristic found 20 NOPAT differing files of 1388: `corpus3/c02nop c03nop c04nop c06nop c08nop`, `corpus7/g51080 g51200 g51370`, `corpus/shape/h019 h021`, ten `S3p7c/mut/a0*` files; the shapes I inspected all fall under this finding. Not individually reduced.

The CHANGELOG ("so no other program changes"), the commit message ("Functions without the pattern are unchanged") and `docs/docs/en/appendix/00-architecture.md` ("Functions without that pattern keep every name unchanged") are therefore false.

Suggested fix: stamp only uses lexically before the declarator (record the token position in `note_outer_use` and compare with the declarator position), or skip stamping where a pending block declaration hides the name; keep the rename gate at `scope_depth == 1` and add a no-pattern two-local test with an unchanged `.mac`.

### 3. BLOCKING by rule (DIFF-WRONG, low likelihood): 64-byte rename buffer truncation collides body-level and nested renames

`enter_block_decl_rename` builds `name#b<id>#<n>` with `snprintf` into a 64-byte buffer (`RENAME_NAME_SIZE`). For a 61-char name both the body-level and the nested rename become `name#b`, for 62 chars `name#`, for 63 chars the original name. Pattern plus a nested same-name shadow is then wrong in both trees with DIFFERENT values: `corpus5/n056.c` (61 chars) and `corpus5/n061.c` (62 chars): want 2010, parent 10, head 1015. At 59/60 chars the head fixes it. At 63 chars both are wrong, including the no-pattern control `corpus5/n067.c` (parent bug). Identifiers >= 64 chars are rejected by the lexer in both trees. Fix: size the buffer from the name length or reject the collision.

### 4. UNCLASSIFIED (DIFF-WRONG): 12 `S3p7c/mut` files

Both trees wrong, different values: `a000071 a000336 a000342 a000771 a000978 a001111 a001268 a001323 a001673 a002056 a002174 a002318` (oraclesplit `crx02cr-o2`, all three modes). By shape: `a000071` has no pattern (finding 2 family); the other 11 contain the pattern plus nested same-name blocks (findings 1 and 3 families). I could NOT reduce them (a ddmin of `a002174` ran 16 min without result and was stopped), so this is shape classification, not proof. Valid C: the oracle ran clean under ASan/UBSan. Re-run after fixing findings 1 and 2; any survivor is a different bug.

### 5. NON-BLOCKING

- Pattern-heavy compile time. `sc/p<N>.c` (N body-level locals, each preceded by a use of the hidden global), best of 5, head vs parent ms: N=100 69/46, 150 181/88, 200 295/26, 250 533/36; N>=300 both fall to the fast path (head 50/48 at 300, 341/321 at 800). Head 100->200 is 4.3x per doubling. The parent is faster only because it compiles that pattern on a cheaper (wrong) path. The no-pattern control `sc/n<N>.c` is the same in both trees (27/28, 62/65, 123/127, 219/226 ms: 4.5x per doubling, pre-existing). Realistic code does not have 100+ such locals, so not blocking by itself; the cost comes from the linear `mir_find_object` scans now reachable by body-level locals.
- Remaining variants the parent also has: for-init local hiding a non-array global declared after a use (`m/fi1.c` pointer global: head = parent wrong; `m/fi2.c` static function: both reject a valid program), same family as the known KV2crx03/04. Block-scope `enum { x = 3 };` after a use hides the global wrongly in both trees (`corpus2/x/x035.c`, `x036.c`; not minimised).
- A pattern `int` counter loses byte narrowing because `narrow_for_counter` gets the renamed name (`m/ct6.c` vs `m/ct7.c`): a missed optimisation, amplified by finding 2.
- `int32_t (**ppf)(int32_t) = &x;` is rejected by BOTH trees ("identifier expected near '('", `m/fp1.c`, `m/fp2.c`): unrelated unsupported declarator.
- Generator artifacts, not findings (head FIXES them): `sizeof x` host-vs-Z80 oracle mismatch and K&R `int` argument to an int32 parameter (`m/sp3.c`, `m/sp4.c`, `m/kr6.c`).
- `local_name_address_taken_in_function(name)` is called with `#`-names at several MIR gates and returns 0 for a renamed local; `mir_private_scalar_object` covers it. Same hazard as nested locals in the parent; no failing program found.
- Docs/commit: the three "no other program changes / unchanged" claims are covered by finding 2. The CHANGELOG table and the two cycle numbers are exact.

## Numbers per task

**Task 1 (completeness).** Generators `gen.py`..`gen7.py` (about 8500 programs of all requested shapes: scalar/array/struct/pointer/function/function-pointer/extern/static globals; scalar, pointer, array, struct, static, const, register, byte, int32, typedef, declarator-list locals; uses as rvalue, store, compound, ++, &, sizeof, subscript, member, call, loop/switch headers, ternary, comma, nested, macro, goto; multiple functions, inline, K&R, recursion, main, nested shadows, parameter hidden by nested local). oraclesplit, modes default,nonarrow,nopeep:
- run1, 5417 files: OK 2604, FIX 13132, REGRESSION 0, SAME-WRONG 478 rows (159 files, parent bug families in finding 5), DIFF-WRONG 39 rows (13 files = oracle artifacts of finding 5 plus `h008`).
- run2, 3508 files (`S3p7c/mut` etc.): OK 6231, FIX 994, REGRESSION 0, SAME-WRONG 908 rows (303 files, same in both trees, not individually classified: 154 value mismatches, 48 `MIR emission is required`, 12 `too many structs`, rest timeouts/size limits/diagnostics), DIFF-WRONG 36 rows (12 files, finding 4).
- run3 (corpus5, 3, 4, 2/n): REGRESSION 0, DIFF-WRONG 2 files (finding 3), SAME-WRONG 5.
- corpus6 (600 files, 59-62 char names): REGRESSION 0, the parent is wrong on all of them.
- run5 `corpus7` (1590 files with a nested shadow added): OK 1501, **REGRESSION 89 files / 178 rows** (finding 1). Runs 1-3 found 0 REGRESSION only because their corpora lack the nested-store shape.
- Finding 2 reproducers found by hand-minimisation (`m10`, `m11`, `m12`).

**Task 2 (scan/gen consistency).** Confirmed asymmetry: SCAN1 uses plain names, GEN renamed ones; the deciders use `source_name` except `narrow_for_counter` (renamed name: finding 2 perf loss). `-g` and `-gline` metadata: no `#` in any `;@dcc-var` / debug line for `m4/a1.c`, `m11/i5.c`, `tests/tuseb4dl.c`; renamed locals appear with the plain source name; `dcc-var` count 52 = 52 head vs parent for `tuseb4dl`. Diagnostics: rgsplit stdout/stderr/rc identical in all 7 modes including `corpus2/n`; no `#name` leaks into a message. `volatile`, `static` locals, VLA, `setjmp`: no differing output found (the repo tests that use them have identical `.mac`; I did not write dedicated VLA/`setjmp` probes for the pattern).

**Task 3 (epoch).** Static proof: `note_outer_use_begin_function()` has one caller (`scan_function_body_ident_counts`, `dcc_func.c:1359`, called once per body at `dcc_func.c:3834`, before SCAN1 and the rewind, so SCAN1 and GEN of one body share one epoch); `record_inline_function_if_simple` runs before the bump and outside `S3P1_GEN`, so it never stamps; `globals[]` starts zeroed so the first function's epoch is 1 and a never-used global (0) cannot match; `unsigned` wrap irrelevant; `symbol >= globals && symbol < globals + nglobals` is correct for the live array; `sym_tables_save/restore` only roll stamps back; a `Sym` copy carries at most the current epoch; `find_global` is an O(1) hash lookup; inlined callees are stored ASTs and do not stamp the caller. I did not exercise the buffered-body path with dedicated probes beyond the corpora. Refuted claim: "stamps are taken only for uses before the declaration in the same function" (finding 2: they are taken when the AST is built, not in textual order).

**Task 4 (identity).** rgsplit `crx02cr-rg` modes plain, `c:-c`, audit, g, gline, verify, nonarrow with `--leak-check --stats`. Repo tests, 1026 files x 7 modes: only `tests/tuseb4dl.c` (new) and `tests/tviewhb.c` (known) differ in `.mac`; apps and perf tests identical; no LEAK; no stdout/stderr/rc difference anywhere. `S3p7d/gen` (60) and `S3p1/cr3` (59): identical. Other corpora: 1388 files with changed `.mac` (shape 217 rows, x 301, n 56, corpus3 100, corpus4 427, corpus5 364, corpus6 3500, corpus7 708 / 101 files, `S3p7c/mut` 3933 / 562 files): 1366 pattern, **20 without** (finding 2). `test_mir_kview_census.py` OK (1 test), `test_mir_kview.py` OK (18 tests).

**Task 5 (sanitizers, scaling).**
- sansplit `crx02cr-s` over my scratch corpus + tests, 9735 files x 4 modes (plain, g, gline, nonarrow): SAN PASS, 38940 compiles, no finding. sansplit `crx02cr-s2` over `probe/S3p7c`: 24 findings, all at the known `expected_arg_type` `dcc_expr.c:1155` site, nothing new.
- timesplit `crx02cr-t --tests` (host bee, 864 ratio rows): median 1.009, p90 1.113, max 1.378 (`tnarwin1.c`), **total 1.008** (limit 1.05): PASS.
- `check-compile-scaling.py`, head vs parent, two runs each: loops 2.35x/2.78x vs 2.63x/3.06x at 300; blocks at 1000: 3.57x/3.62x (0.238 s/0.242 s) vs 3.28x/3.29x (0.234 s/0.219 s). Nested-block shape is superlinear in both trees; head up to about 10% slower at 1000. Pattern-heavy series: finding 5.

**Task 6 (test teeth, docs).**
- `tests/tuseb4dl.c` on the parent fails (e.g. `< 22 > 1000`), passes on the head, peep and nopeep. `tests/baselines/tuseb4dl.txt` is byte-identical to the clang output (`cmp`).
- Teeth: with `outer_use_before_decl` reduced to `return 0 && ...` the test fails in both modes (about 20 differing lines). It does not cover findings 1-3: no nested same-name store after a renamed local, no no-pattern two-local function.
- `git diff bd3c90ed a4607603 -- tests/perf_baselines.csv`: exactly the `tviewhb` row change (242726->243227 = +501 = +0.21%, 245717->245987 = +270 = +0.11%) plus the appended `tuseb4dl` row; matches the commit message and CHANGELOG table. Docs statements wrong: finding 2.
- `verify-batch.py check` run on MY worktree (the worker tree is read only): PASS clean, descends, files (10 changed, 1 new test), deadcode 103 (limit 103), strays; FAIL gate (no gate history in my worktree: expected) and perf (only the `tviewhb` row: known, not reported). No dead-code increase.

---

## Re-review at f5136b68

VERDICT: BLOCKING

One blocking item only (D1, a wrong/misleading debug name for a renamed local; rule: "a wrong or misleading debug name for a renamed local"). Round-1 findings 1-3 are fixed, there is no REGRESSION in any oracle run, no sanitizer finding beyond the known site, no compile-time regression, and every `.mac` change in a function is explained (pattern, or the documented nested 62/63-char fix). If the orchestrator accepts the worker's documented debug-name edge, the verdict is NON-BLOCKING ONLY (D1 becomes Medium, N1/N2 non-blocking).

**DONE (numbers)**
- (a) oraclesplit (peep, nonarrow, nopeep), head vs parent:
  - run1 (16,984 files x 3 modes, includes corpus7 = 4770 files OK, corpus5/6, `m*`, `sc/*`, `S3p7c/*`): **REGRESSION 0**. Classes FIX 18841, OK 22018, SAME-WRONG 5068, DIFF-WRONG 216 (72 unique files). MODEDIV only `h008`, `kr1`, `kr2` in nopeep (K&R int literal to int32 parameter, undefined; `1L` variants `m14/k1l.c`, `k2l.c` equal clang).
  - Every DIFF-WRONG classified: 12 `S3p7c/mut` files (head never has more bad lines than the parent, same pre-existing for-init/enum-hiding lines), `corpus/gen g44xx g46xx g49xx`, `m/sp3 sp4`, `sc/p200-p800` (sizeof / 16-bit-sum host-oracle artifacts; where they differ the head is the correct one for dcc semantics).
  - r2 (corpus8 + m13, 181 files): REGRESSION 0, MODEDIV 0. DIFF-WRONG `k151`, `k164` = the same K&R UB artifact.
  - r3 (m14, 36 long-name shapes q01-q36, 58-63 chars): REGRESSION 0, OK 24, FIX 87, SAME-WRONG 3, DIFF-WRONG 3 (q19, q20 = finding N1 below).
  - New hunts `m14/a1.c`, `m15/b1-b8.c` (macro uses, `#include`d text, declarator lists `a = x, x = ..`, `&x` in same declaration, other-function use between bodies, for header/nested block before the declarator, nested local also hiding the name, K&R/static/inline, static-local initialiser, function/array/struct-name hiding, switch, inlined callee reading the global): head == clang in peep and nopeep for all; the parent is wrong on all of them.
- (b) rgsplit identity (tests + corpora, 7 modes on tests, 4 on corpora, `--leak-check`): no LEAK, stdout/stderr identical. `tests/`: only `tuseb4dl` (new), `tviewhb` (documented perf cells) and `tinlcap5` (`-g`/`-gline`, debug names only) differ. 6052 corpus files differ in some mode (6039 plain). 53 files differ in compile rc only: parent dies with `dcc: fatal: MIR emission is required`, head compiles (improvement).
  - Independent per-function detector (`probe/crx02/cr/patdet3.py`: compile both trees, compare per-function `.mac` chunks, detect the pattern from clang-preprocessed text) over 11,530 files: 6107 changed functions, ALL have the pattern; exactly 12 changed functions without it, all nested 62/63-char names (`corpus5/n067`, `sw3/..n067`, `corpus8/l050 l056 l062 l063 l068 l069`, `m14/q25 q31 q33`; the documented parent-bug fix). 426 head compile failures all also fail in the parent. The 20 round-1 NOPAT files: 18 now identical; `corpus/shape/h019`, `h021` are real patterns (`int32_t a = x, x = a + 1`: use in the same declaration list; head == clang, parent wrong), so the rename is correct.
  - `m5/b4`, `m7/d1 d2 d7`, `m9/f6-f8`: identical to the parent.
- (d) sansplit (ASan+UBSan, 4 modes): tests + `m m4 m13 m14 m15 corpus5 corpus8 corpus/shape` (1412 files, 5648 compiles) **PASS**, no finding; `S3p7c` + `corpus7 corpus6 sc sw3 corpus/self` (~9800 files x 4 modes): 24 findings at **one site only: `expected_arg_type` `src/dcc/dcc_expr.c:1155` (the known one)**.
- (c) source analysis: positions comparable (macros/includes expand in one buffer), epoch bump per function, `sym_tables_save/restore` restore the new fields, `mir_is_body_block_name` cannot match a nested name (nested ids start at 1, a 61-char nested cut to `name#b` has no `#b0#`).

**Findings so far**
- **D1 (BLOCKING by the literal rule "a wrong or misleading debug name for a renamed local"; Medium in practice).** `debug_symbol_name` cuts at the first `#`, so a renamed local of 59+ chars shows only its 58 stem chars. Reproducer `probe/crx02/cr/dbgdrv.py` (MI session on the head build): 61-char global + body-level local of the same name declared after a use: `-stack-list-locals` shows the local under a 58-char name (value 3, correct) but `-data-evaluate-expression <full 61-char name>` returns **100, the shadowed global's value**. Two renamed locals sharing a 58-char prefix show identical names (`m14/q22.c -g`). Regression vs parent in a program WITHOUT the pattern: `tests/tinlcap5.c -g/-gline` (62/63-char nested locals: parent showed the full name, head 58 chars; also `corpus8/l049 l051 l054 l055 l057 l060 l061 l066 l067 l072`, `corpus5/n062` in `-g`). Offsets, pairing and names of <= 58 chars are identical. The worker documents this as a known edge, but the rule has no documented-edge exemption. Fix: keep the source spelling for the debug name (side table or field filled at rename time) instead of cutting the internal name.
- **N1 (NON-BLOCKING, same bug in the parent).** 61-char NESTED names still collapse to `name#b` for every block: nested local + inner block redeclaring the same 61-char name gives wrong code in both trees. Reproducers `probe/crx02/cr/m14/q19.c` (want `81 91`, head and parent `213 223`) and `m14/q20.c` (DIFF-WRONG: want `270 281`, parent and head differ, both wrong). 59/60/62/63 chars are right in the head. Deliberate (cutting nested <= 61 changed `.mac` of `tinlcap5/6`), but not listed among the worker's remaining edges.
- N2 (NON-BLOCKING, pre-existing in both trees): nested local of >= 32 chars without a global of that name is rejected (`m13/s3.c`, `m13/s5.c`); `#undef` inside a function body re-lex (`corpus8/c120.c`, `c139.c`) fails in both trees.
- Round-1 reproducers `m4/a1`, `m11/i5`, `m12/j5`, `m10/h3 h4`, `corpus5/n056 n061 n067`: all equal clang now. Round-1 findings 1-3 are fixed (finding 3 except the 61-char nested variant N1).

**Remaining checks (done after the interim note)**
- (d) timesplit (`--tests`, 1026 files x 3 modes x 5 rounds, bee, idle host): **median 1.008, p90 1.112, total 1.006** over 855 rows (max 1.325 `tugpath.c` gline, noise); PASS. `check-compile-scaling.py` head vs parent, 3 runs each: identical in the quiet run (loops 300: 0.177 s vs 0.181 s; blocks 1000: 0.269 s vs 0.276 s, ratio 3.99x in both = the pre-existing quadratic body-level behaviour); earlier runs under load differed by noise only. Scaling unchanged.
- (c) further probes: `m15/c1.c` (static, `const`-folded, `register`, array, VLA, struct, `uint8_t` narrowed, pointer local after a use of the same-named global): head == clang in peep and nopeep, parent wrong. Names sharing a 58-char prefix, body-level vs nested and two body-level renames, 58-63 chars (`m14/q01-q36`): all correct except the N1 61-char nested shapes. No `#` can reach an identifier (macro pasting cannot produce it); `m15/b1.c` pastes names.
- (e) `git diff bd3c90ed f5136b68 -- tests/perf_baselines.csv`: exactly the `tviewhb` row plus the appended `tuseb4dl` row. `verify-batch.py check` on my worktree: PASS clean, descends, files (11 changed, 1 new test), **deadcode 103 (limit 103)**, strays; FAIL only gate (no gate history in my worktree) and perf (the `tviewhb` row, documented). Docs: CHANGELOG/architecture/README claims match the code, with two inaccuracies, both NON-BLOCKING: (i) CHANGELOG says "renames of 59 to 63 character names no longer collapse into each other", which is not true for nested 61-char names (N1); (ii) the CHANGELOG does not mention the shortened debug name (only the architecture page does, D1). Commit message: same two points.
- Not done: teeth runs (dropping the `#b0#` guard / the position compare) were not repeated in my worktree to save budget; the worker reports both fail; the round-1 reproducers of finding 1 (`m4/a1`, `m4/b1`, `m4/b2`, `m10/h3`, `m10/h4`, `m11/i5`, `m12/j5`) are all equal to clang, and `tests/tuseb4dl.c` equals the clang output in peep and nopeep (parent fails).
- Cleanup: scratch `.mac` and `wk/*` deleted, no processes left, `git status` of `/home/dave/dcc-wt/cr-crx02` clean at f5136b68. Sanitizer copies were removed by sansplit.

**Summary (<= 150 words).** VERDICT: BLOCKING, one item. D1: a renamed local of 59+ characters gets a 58-char stem as its debug name; in a debug-host MI session the local is listed under the cut name and evaluating the real source name returns the shadowed GLOBAL's value (100 instead of 3); `tinlcap5 -g` regresses versus the parent in a program without the pattern. Everything else holds: oraclesplit REGRESSION 0 on all corpora (corpus7 4770 OK), every DIFF-WRONG is a host-oracle artifact or pre-existing, no unexplained `.mac` change (6107 changed functions all have the pattern; 12 are the documented nested 62/63 fix), sansplit only `dcc_expr.c:1155`, timesplit 1.006, scaling unchanged, deadcode 103, perf rows as documented. Non-blocking: N1 (61-char nested same-name collision, `m14/q19.c`, same in the parent), N2 (pre-existing >=32-char nested rejection and `#undef` re-lex).
