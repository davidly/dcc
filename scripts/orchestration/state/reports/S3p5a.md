# S3p5a: decline narrowing for dependencies written outside the scan window (BUG-270, BUG-271)

Branch `bind/s3p5a`, head `dfc5696d` (one commit on `fa678690`). Not pushed.

## Change (old engine only, unconditional, no env gates)
- `Sym.decl_pos` (offset just past a local's declarator, set in `decl_install_local`) and `struct NarrowWindow {start,end}`
  (source span of the speculative scope), passed from `try_narrow_local_int_array` / `try_narrow_register_scalar`
  into `narrow_array_is_byte_safe` / `narrow_scalar_is_byte_safe`.
- `narrow_dep_has_unseen_write` (dcc_array_narrow.c), consulted for each local dependency after the existing `has_init` test:
  unsigned-byte-typed dependency: trusted (type bounds every write); non-`SC_LOCAL` (static, block extern): declined;
  local: declined if its name is mentioned in the raw text between its declaration and the window start; and, when the
  window is in a nested block of the dependency's block, declined if the rest of that block (after the window)
  mentions the name or any defined macro (text not yet macro-expanded) or its end is not found. That last part fixes
  the loop-carried / backward-goto shapes (x271) with the same textual rule.
- `narrow_scan_text` skips comments, literals, directives, member names and numbers. No arena, no malloc, no new
  persistent state.
- `try_narrow_for_counter` untouched.

## x271: FIXED (not left open)
The goto/loop rule was neutral: 0 MAC diffs on the 1004-file RG and on the 4265-file reviewer corpora.

## Proofs (head dfc5696d)
- gate-auto full tnarwin1,tnarwin2,tnarwin3: `dfc5696d full PASS clean` (history.txt).
- rgsplit 1004 files x 5 modes, env unset and `DCC_BIND_AUDIT=1` vs s3p5-base `fa678690`: only tnarwin1/tnarwin2 differ (new
  tests, expected; plain/g/gline/stk, nonarrow identical). Zero diffs in existing apps.
- Corpora (S3p3a/cr, cr2, S3p1/cr, S3p5 cr3b: 4265 files, plain): 0 differ (`probe/S3p5/cra-out`, `cra.log`).
  An earlier run showed 6 DIFF lines (rc 0 vs 1) that were environmental (/tmp quota); re-run of those 6: 0 differ,
  full rerun at the head: 0 differ.
- fuzzsplit: BLK1 161 ok / 39 limit-only; BLK2 171 / 29 limit-only (first run had 1 FAIL seed 17449 `cannot write MIR
  selected stream` = fwrite to a full /tmp; seed passes alone and the BLK2 re-run is 171/29); FLT 118 ok / 2 INVALID;
  FRONT 34 ok. Identical to the parent tallies.
- Perf: 3 appended rows (tnarwin1..3), `git diff fa678690 -- tests/perf_baselines.csv`: 0 `-` lines. perf-rows-changed=0.
- deadcode 103 (same list as base); MIR host 7/7 plain and 7/7 ASan/UBSan; debugger host 10/10.
- ASan/UBSan `dcc` (clang, -fno-pie) over all tests/*.c (incl. tnarwin1-3) and hunts h01-h07: no sanitizer report.
- Compile time (user+sys, best of 7): a1 280/280 ms, attnc11 250/250, cint 980/940-990, tcapblk 2290/2300, tbigfunc
  1470/1460 (base/fix); tests/*.c corpus 3 rounds: 30.4/30.2 s average (base/fix): no measurable cost.

## Tests
- `tests/tnarwin1.c` (pre-window writes, 16 shapes), `tnarwin2.c` (loop-carried, goto, static, K&R, switch),
  `tnarwin3.c` (controls: unsigned-byte dependency, block counters, kept narrowed). Baselines from host gcc, checked with
  clang. tnarwin1 and tnarwin2 FAIL on `fa678690` (runall fast+nopeep and the narrow-diff check) and pass on the fix.
- `scripts/tests/test_mir_integer_optimization.py`: two methods comparing MAC with `-fno-narrow` (declined shapes equal;
  the unsigned-byte and block-counter controls differ). The declined methods fail on base (8 subtests), pass on the fix.
- Note: `-gline` is excluded from those comparisons because the MAC carries the (temp) file path.

## Hunts (`probe/S3p5/hunt`, clang oracle via chk-style hunt.sh; plain, nopeep, stack-check, nonarrow)
h01-h07: ~70 shapes (nested blocks, for/while/do, switch, ternary, `+=`, `++`, `*p=` alias, callee `&e`, struct field and
`p->f`, long/unsigned/volatile/register/K&R/param dependencies, array and global-array dependencies, goto into block,
nested loops, comma, macro). The fix passes all four modes for all of them. The base miscompiles h01, h02, h06 (p03
unsigned, p06 volatile, p07 nested loops, p08, p10, p11, p15) and h07 (q02-q06, q08-q10), so the same hole covered
more shapes than the two logged ones. No still-wrong shape found; nothing new for `gaps/`.

## Known cost (conservative)
- Any defined macro name after the window, in a nested block of the dependency's block, declines the narrowing (the
  text is not expanded yet); same-named redeclaration in a later block and for-init dependencies likewise decline.
  Corpus-neutral; harmless when it occurs.
- x272 (frame leak) is untouched, as decided.

## Notes for S3p7
The textual rule is an OLD-engine stand-in; the NEW (id-based) engine needs the equivalent "all writes to the dependency
object, anywhere in the function" fact. tnarwin1/2/3 are the oracle tests for the flip.
