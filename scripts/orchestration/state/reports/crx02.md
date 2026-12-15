# crx02: use before a later same-name local

Branch `bind/crx02`, one commit `a4607603` (amended from `1c908421`; the proofs below ran on `1c908421`, whose only difference is the re-recorded `tviewhb` cells, CHANGELOG entry and commit message) on `bd3c90ed`. Not pushed.

## Root cause
Function-body (scope depth 1) locals keep their plain source name as the MIR name. A use of the global `x` before
`int *x = ...` is lowered with insn name `"x"` and no object (`DCC_MIR_REPORT=1 DCC_MIR_FUNCTION=f2`). The late
name-keyed accessors (`mir_scalar_memory_location` -> `mir_declared_location(insn->name)` over `mir.declared_names`,
`dcc_mir_spilled_cfg.c` ~32238) then resolve both to the local's frame slot. The AST binding (`n->sym`) was already the
global; the collision is only the name key. Nested-block, for-init and static locals already avoid it via
`enter_block_decl_rename` (`name#b<id>#<n>`), but that returned early for `scope_depth <= 1`.

## Fix
`note_outer_use()` (called from the GEN-pass AST_IDENT build, `dcc_ast_build.c`) marks, per function (epoch bumped in
`scan_function_body_ident_counts`), each file-scope Sym an identifier bound to. `enter_block_decl_rename`
(`dcc_symbols.c`) now also renames a depth-1 local, but only when its name was already used for such a symbol in this
function. Earlier uses keep the global name, later ones resolve through the rename stack. O(1) per identifier/declaration.
Programs without the pattern are byte-identical.

## Evidence
* Six reproducers + my probes p01-p03 (scalar/byte/pointer/array/struct/static/const/register hiders; assign, compound,
  ++/--, sizeof, &, loops, switch, nested use-before-decl, param, function name, `int a = g, g = 3;`): SAME as clang
  in peep, nopeep and -fno-narrow; all WRONG on parent.
* New test `tests/tuseb4dl.c` (+ baseline, appended perf row): passes; wrong on parent.
* rgsplit (1159 files x 5 modes): only differences are the repro/probe files, `tuseb4dl` (new) and **`tviewhb`**.
  Every other test, gen and cr3 file has an identical `.mac`.
* oraclesplit (3521 files x 3 modes): REGRESSION 0, MODEDIV 0 (new), 908 FIX (the six reproducers and many S3p7c mutants).
  12 `S3p7c/mut` files are DIFF-WRONG: wrong in both trees with different values; bad-line counts parent -> cur:
  a000071 2->1, a000336 2->1, a000342 2->1, a001111 4->2, a001323 3->1, a001673 2->1, a002056 3->1, a000771/a001268/
  a002318 2->2, a000978/a002174 3->3 (never worse; remaining wrongness is a different, unreduced bug).
* sansplit: 8 findings, all the known `dcc_expr.c:1155` site (`proto_types[16]` overflow on a mutant); file not touched
  here; no parent sanitizer build needed.
* timesplit (--tests): total 1.008, median 1.007, max 1.348 (timhome.c); PASS.

## Accepted cells (orchestrator decision): `tviewhb`
| App | Column | Old | New | Change |
| --- | --- | ---: | ---: | ---: |
| `tviewhb` | `peep_cycles` | 242,726 | 243,227 | +501, +0.21% |
| `tviewhb` | `nopeep_cycles` | 245,717 | 245,987 | +270, +0.11% |

Sizes unchanged. Evidence: in `tests/tviewhb.c` `f2` (`q = (... x ...); int32_t *x = &q;`, global `int8_t x`) the parent
`.mac` loads the value with `ld l,(ix-6)`, `ld h,(ix-5)`, `ld de,0`, i.e. through the pointer slot that is never written
before that use. Mine loads `ld a,(_x)` and sign-extends to 32 bits. Only `f2` differs (plus renumbered `_Z00nn` labels).
`tests/baselines/tviewhb.txt` still matches (runall passes), and `chk.sh` shows the output equals clang's in peep and
nopeep for BOTH trees; the parent's agreement is incidental (it reads an unwritten slot), the new code is correct by
construction. Only these two numbers changed in `tests/perf_baselines.csv`; the `tuseb4dl` row is as first recorded.
CHANGELOG.md has the cell table; the commit message states that exactly two cells moved.

## Final gate on `a4607603`
`gate-auto full`: build, unit, diagnostics, known-bugs, diff-check, runall-stack, runall-nostack PASS; `perf-rows` FAIL
listing exactly `-"tviewhb","242726","245717","5376","5504"` (the two accepted cells) and nothing else. The gate therefore
has no `full PASS clean` line. `verify-batch check --base main --deadcode`: clean, descends, files, deadcode (103) and
strays PASS; `perf` FAILs only on that same `tviewhb` row; `gate` FAILs only as a consequence of the `perf-rows` step.

## Adjacent gap reproducers (`KV2crx01/03/04`, copied to `probe/crx02/work/gx01/03/04.c`, chk.sh peep and nopeep)
* **KV2crx01 is cured**: parent prints `337 4595 4591` (peep) / `337 4867 4895` (nopeep), mine matches clang
  `338 342 330` in both (the block uses global `a` before the later VLA `a`: the same pattern).
* KV2crx03: unchanged (`4 4 4 4` vs clang `9 19 9 509`, both trees, both modes).
* KV2crx04: unchanged (hangs/no output in both trees; clang `6`).

DONE: crx02 fixed in one unpushed commit a4607603 on bind/crx02. Six reproducers plus probes match clang (peep, nopeep, -fno-narrow); oracle REGRESSION 0, MODEDIV 0; time 1.008; dead code 103; rgsplit changes only tuseb4dl and tviewhb. The two accepted tviewhb cycle cells are re-recorded (+501/+270) and documented. Final gate fails only perf-rows, listing exactly those two cells; verify-batch fails only perf and its consequence gate. KV2crx01 is cured; crx03/04 unchanged.

## Round 3 (blocking review `reports/crx02-cr.md`), amended commit `f5136b68` on `bind/crx02` (one commit above `bd3c90ed`)

### Root causes and fixes
1. **Merged renamed body-level + nested local.** `mir_find_object`'s same-stem fallback (and the same fallback in `mir_get_object`
   and `mir_stale_vla_probe`) handed a `#b` name the object of any other `#b` object with the same stem. A body-level
   local has no declaration span to tell it apart from a nested one. New `mir_is_body_block_name` (`#b0#`; the body block id
   is always 0, nested ids are >= 1): the three fallbacks skip such names, so the body-level local is found exactly.
2. **Rename fired without an earlier use.** `note_outer_use` stamped every identifier bound to the file-scope symbol, and
   the lookahead of an earlier declaration builds LATER statements before the later local exists, so uses that follow the
   declarator were stamped. The record is now a position: `Sym::outer_use_pos` keeps the EARLIEST source position of a
   bound identifier per function epoch (`note_outer_use(sym, g_lex.tok_start_pos)`, O(1) per identifier; the epoch starts in
   `scan_function_body_ident_counts` through `note_outer_use_begin_function`). `outer_use_before_decl` renames only if
   `pos < g_lex.tok_start_pos` at the declarator (the lexer is past the name, so the declarator's own initializer is not
   "earlier"; a use in the same declaration list before it counts). Positions compare because macro and `#include`
   expansion rewrite one buffer.
3. **64-byte buffer.** `make_block_rename_name` cuts STEM characters and keeps the whole `#b<id>#<n>` suffix. It is used for
   every function-body rename (59..63 character names) and for a nested rename of a 62/63 character name (its plain
   spelling lost `#b` and equalled the outer name, parent bug `n067`). A nested name of at most 61 characters keeps the
   parent's plain spelling.
   Design note: I first applied the stem cut to ALL nested names. That changed `.mac` of `tinlcap5/6` (61-character global
   + sibling-block local; the S3p4 inline-callee binding is written against `name#b`), breaking "no `.mac` change without
   the pattern", so it was narrowed to 62/63. (Round 3 left the debug name of such a renamed local cut at the first `#`;
   that was wrong and is fixed in Round 4 below.)

### Evidence (final head `f5136b68`)
* Reproducers equal clang in peep AND nopeep: the six originals (`v1 v2 crx02 kh0055 kf0013 kc0015`), `m4/a1 a6 a8 b1 b2`,
  `m2/rg1`, `m10/h3 h4`, `m11/i3 i4 i5`, `m12/j5`, `m5/b4`, `corpus5/n056 n061 n066 n067`, `corpus7/g52550`, plus
  `work/r3/inl.c` (59..63 character names x body-level / nested / inlined global read; parent DIFF in peep and nopeep, head SAME), `s1.c`, `nn1.c`, and `tests/tuseb4dl.c` (now with 61/62/63-character body-level + nested
  cases and a 63-character nested-only case; baseline verified against clang; parent DIFF). Teeth: dropping the `#b0#` guard
  fails `tuseb4dl`; dropping the position compare keeps the output right but changes the `.mac` of `no_earlier_counters`
  (20 lines, byte narrowing lost), so the compare is what keeps the no-pattern output identical.
* rgsplit (modes plain c audit g gline verify nonarrow, `--leak-check`, stdout/stderr/rc/.mac): no LEAK, no stdout difference.
  `tests` (1026 files): only `tuseb4dl` (new), `tviewhb` (the two accepted cells) and `tinlcap5` (-g/-gline debug names only).
  `corpus/shape corpus2/x|n corpus3..7 S3p7c/mut probe/crx02` (S3p7d/gen 60 and S3p1/cr3 59 files: identical): 5,937 changed
  files outside my scratch copies. 371 err+rc differences = 53 `corpus/gen` files where the parent dies `MIR emission is
  required` and head compiles (fixed pattern files).
  **No-pattern proof**: I built a scratch copy of the head with a trace line in `enter_block_decl_rename` and compiled all
  5,937 changed files: 5,933 renamed a function-body local (an earlier use exists by construction) and the other 4
  (`n062`, `n067`, `sw3/..n067`, `tinlcap5`) renamed a nested 62/63-character name. NOT ONE changed file had no body-level
  rename. Controls: `tcommbk`, `tinlcap6`, `m11/i5` (nested renames only) are `.mac`-identical to the parent. Scratch copy deleted.
* oraclesplit (default,nonarrow,nopeep) on the final head: A = tests + `probe/crx02` (9,622 files): **REGRESSION 0**, MODEDIV
  new 3 (see K&R below), 15,540 FIX rows; B = `S3p7c/mut`: **REGRESSION 0, MODEDIV 0**, 877 FIX. The reviewer's `n056 n061
  n066 n067 a1 i5 j5 b4` are OK/FIX.
* **DIFF-WRONG (both trees wrong, different output) fully classified**, none caused by the rename:
  - 12 `corpus/gen` (`g4415 g4416 g4428 g4430 g4676 g4677 g4689 g4691 g4908 g4909 g4921 g4923`), `m/sp3`, `m/sp4`: `sizeof`
    of a struct/pointer global differs between the host oracle (8) and dcc (6/2): spurious ABI artifacts. `work/r3/gvs.c`,
    `gvp.c`, `spv.c` (compare to `sizeof(type)`) are SAME on head and `spv.c` DIFF on the parent.
  - `sc/p200..p800`: the oracle's sum overflows 16-bit int (invalid oracle).
  - `corpus/shape/h008`, `m/kr1`, `m/kr2` (the MODEDIV, nopeep): an old-style K&R `int32_t q;` function is called with an int
    literal: undefined on dcc (the callee reads stack garbage for the high word). Wrong in both trees and peep/nopeep
    differ in both (parent `42074115`/`400556035`, head `42076115`/`400558035`, want `2003`). `work/r3/krv.c` (an `int32_t`
    argument) is SAME on head in both modes, DIFF on the parent.
  - 12 `S3p7c/mut` (+ `red/r2174`): different PRE-EXISTING bugs, each reduced to a small file that gives the identical wrong
    value on head AND parent with no rename pattern: for-init scalar hiding a local array/pointer
    (`work/r3/red/fil.c` want 6 got 0; `fip.c`/`r0336.c` want 18 got 16; `r0978.c` 63/7; `r1111.c` 57/33; `r1323.c` 13/7;
    `r1673.c` 32/8; `r0771.c` 12/8 (= `a001268`); `r2318.c` 4/9; `a002056` reduces to 25 lines (`lred.py`); `a002174` ~ `r2174`:
    `t1.c`/`fil.c`): the KV2crx03 family; `r0071.c`: a body-level `enum { x = 86 }` hiding a global long (want `87 88` got
    `2001 2002`): the known block-scope enum bug. Reproducers and the line reducer are in `probe/crx02/work/r3/red/`.
* gate-auto full: build, unit, diagnostics, known-bugs, diff-check, runall-stack, runall-nostack PASS; `perf-rows` FAIL listing
  exactly the one `tviewhb` line (the two accepted cells); `tuseb4dl` is a new row (411,762 / 414,776 / 9,088 / 9,472).
  `verify-batch check --base main --deadcode`: clean, descends, files, strays, **deadcode 103** PASS; `gate` and `perf` FAIL (that row).
  `sansplit` (tests + corpus7/5/6/4/shape + S3p7c/mut, 5,956 files x 4 modes): only the known `dcc_expr.c:1155` site (8 findings).
  `timesplit --tests`: total **1.008**, median 1.008, max 1.399 (`tpredmsk.c`). `test_mir_kview_census.py`, `test_mir_kview.py` pass.
* Scaling: `check-compile-scaling.py` head vs parent identical within noise (loops 300: 0.220s/0.223s; blocks 1000:
  0.287s/0.283s). Pattern-heavy `sc/p<N>` (N body locals each preceded by a use of the global), min of 3, head: p100 78 ms,
  p150 205, p200 338, p250 608 (about 4.3x per doubling); parent 57/114/30/44 ms. The no-pattern control `n<N>` grows
  identically on BOTH trees (34/84/150/244 ms for n100/150/200/250): the same pre-existing linear object scans in MIR promotion
  that any program with N locals pays; the parent is only faster on `p<N>` because it took the wrong, cheaper path (its
  `p100` MAC is 2287 lines against 1253). Beyond N ~ 300 both trees stop promoting (p300 62 ms). The new code adds no scan:
  `note_outer_use` is O(1) per identifier and the MIR guard is one `strstr` per fallback.

DONE: crx02 round 3 is in the single unpushed commit f5136b68 on bind/crx02. All three review findings are fixed at the root (exact `#b0#` lookup, earliest-use position, suffix-preserving rename names); the six originals and all review reproducers equal clang in peep and nopeep; oracle REGRESSION 0 (MODEDIV only the explained K&R UB files), every DIFF-WRONG classified or reduced; every changed `.mac` provably contains the pattern or a 62/63-char nested shadow; dead code 103; time 1.008; sansplit only the known site; perf-rows lists exactly the two tviewhb cells.

## Round 4

Finding D1: the debug name of a renamed local of 59+ characters was a cut stem (`debug_symbol_name` cut the internal
name at the first `#`, and the internal stem itself had lost characters), so the debug host evaluated the full source
name to the shadowed GLOBAL (100 instead of 3), two renamed locals sharing a 58-character prefix showed one name, and
`tinlcap5 -g/-gline` plus the `corpus8/l0xx`, `corpus5/n062` files regressed against the parent.

Fix (debug-name plumbing only; the rename, MIR lookup and every internal/asm name are unchanged):
- `struct Sym` gets `const char *debug_name` (NULL by default, zeroed by the existing memsets, 8 bytes).
  `sym_note_debug_name` (called from `decl_install_local` next to `mir_note_declared_symbol`) stores a heap copy of
  `r->source_name` when the stem of the internal name differs from it; `debug_symbol_name` prefers it.
- The `;@dcc-loc` lines are built by a second site (`mir_debug_declared_name`), which re-derived the name from the
  internal one. It reads a new per-declaration column `mir.debug_decl_names` (set in `mir_note_declared_symbol`).
  The column is deliberately not named `declared_*`: it is debug text only and not part of the kview digest census
  (`test_every_declared_and_alias_member_is_in_a_digest_table`, which my first spelling `declared_debug_names` tripped).
- Rejected: a per-function side table keyed by internal name (ambiguous across functions, quadratic lookup).

Docs: CHANGELOG, architecture appendix, `src/dcc/README.md` and the commit message no longer claim that 59 to 63
character renames all stop colliding or that a shortened debug name is a known edge. They state: function-body renames
never collapse; nested 62/63-character shadows keep `#b`; nested same-name shadows of exactly 61 characters still
collide as in the parent (N1, not fixed); debug names keep the exact source spelling.

Test: `test_renamed_long_local` in `src/dcc_debug_host/tests/dcc_host_integration.py` (real dcc build, MI session: the
61-character renamed local is listed under its full name and `-data-evaluate-expression <name>` returns 3). It passes
at the head and fails (`-stack-list-locals` lacks the full name) with the `f5136b68` compiler. `tuseb4dl` and its perf
row are unchanged.

Evidence (head `380856d4`):
- `rgsplit` vs `f5136b68` (`/home/dave/dcc-wt/cr-crx02`), 7 modes (plain, c, audit, verify, nonarrow, g, gline,
  leak-check) over `tests` (1026 files) and `probe/crx02/cr` (8968 files): zero differences in plain, c, audit, verify,
  nonarrow, stderr, rc and leaks. The only differences are `.mac` in `-g` (502 files) and `-gline` (602 files); a
  per-file diff of all of them shows every differing line is a `;@dcc-var`, `;@dcc-var-end` or `;@dcc-loc` line.
- Against the TRUE parent `bd3c90ed` (`crx02-par`) `tests/tinlcap5.c`, `corpus8/l049 l051 l054 l055 l057 l060 l061 l066
  l067 l072` and `corpus5/n062` in `-g` and `-gline`: the whole `.mac` is now identical apart from the version line.
- `q22.c -g`: both locals show their full 61-character names (`...ab`, `...ac`).
- Gate `full`: only `perf-rows` fails, listing exactly the accepted `tviewhb` row; the unit step (including
  `test_mir_kview.py`, 18 tests) passes. Dead code 103 (`verify-batch --deadcode`, fails only gate and perf for the
  same reason).
- `sansplit` (tests + corpus7, corpus5, corpus8, m14, corpus6; plain, g, gline, nonarrow): PASS, 13,988 compiles, no
  finding. `check-compile-scaling.py` head vs parent: identical within noise (loops 300 dcc 0.221 s vs 0.221 s, dccpeep
  0.288 s vs 0.274 s; blocks 1000 dcc 0.277 s vs 0.267 s).

DONE 380856d4: round 4 fixes D1 (exact source spelling in `;@dcc-var`, `;@dcc-var-end` and `;@dcc-loc`; internal names and plain `.mac` byte-identical to `f5136b68`); the no-pattern `-g/-gline` regression is gone; docs, commit message and a debugger test corrected.

