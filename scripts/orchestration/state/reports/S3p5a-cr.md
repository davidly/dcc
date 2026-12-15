# S3p5a code review (hunting): `bind/s3p5a` dfc5696d on fa678690

Artefacts: `/home/dave/dcc-plan/probe/S3p5a/cr/` (probes `p0NN.c`, `pr.sh`, `genfz.py`, `fzrun.sh`, `fzclass.py`, `genbig.py`, `fz1/`, `fz2/`, `extra/`, `asan/`).
Review worktrees: `/home/dave/dcc-wt/cr-s3p5a` (fix), `/home/dave/dcc-wt/cr-s3p5a-dbg` (instrumented scratch copy).

**VERDICT: NON-BLOCKING ONLY**

## Blocking findings
None.

## What was checked (all clean)
- **Tests fail on parent:** tnarwin1 and tnarwin2 FAIL on s3p5-base (nearly every output line differs) and PASS on the fix (peep and nopeep). tnarwin3 is a control and passes on both. Its MAC differs with vs without `-fno-narrow`, so it stays narrowed. The three baselines match clang.
- **Python test:** the new `test_narrowing_*` cases use the right assertions (declined: equals `-fno-narrow`; kept: differs). `perf_baselines.csv` only gains the 3 new rows. BUG-270/271 rows in `compiler-bugs.md` are well formed and no id collides with another branch.
- **Regressions:** MAC, rc and logs are identical between fix and base for plain, `-g`, `-gline`, `-fstack-check` and `-fno-narrow` on z88dk-benchmarks, tests/known-bugs and src/apps (46 files; 230 comparisons, 0 diffs). The worker's rgsplit on 1004 + 4265 files also reports 0 diffs. No perf app loses narrowing.
- **New random programs:** `genfz.py` fz2 (100 programs, hidden-write dependencies: int/uns/long/static/pointer/chain): the fix narrows 0 of 100 (the parent narrowed 76 of 100) and has 0 wrong outputs, so no hidden-write shape was found. Probes p001, p003–p007, p010, p011 and p018 (#if 0 with unbalanced braces, macros before/after the window, line continuation, mid-function `#include`) are FIXED and correct.
- **Crashes and sanitizers:** an ASan/UBSan build of dcc compiled all probes and all 810 tests/*.c with no report. The only rc=1 is tests/tgnuexpr.c, a deliberate diagnostic, identical on the base.
- **Compile time:** at most ~+25% on pathological input (400 arrays + 300 macros: 5.44 s → 6.74 s; 800 arrays + 300 macros: 24.2 s → 28.6 s). Never near 3x. `find_define` is bounded by MAX_DEFINES = 512.
- **State:** `decl_pos` is set in the fresh-allocation branch of `decl_install_local`, and offsets all index one spliced `src` buffer, so they stay consistent across includes. Macro expansion only touches text ahead of the lexer.
- **Dead code:** by inspection every new function, enum value and struct is used. `deadcode.sh` was NOT run (it writes to /tmp, which is forbidden here).

## Non-blocking: wrong on BOTH parent and fix
Each was confirmed with `sh probe/S3p5a/cr/pr.sh pNNN.c`: dcc differs from clang in all narrow modes and agrees with clang under `-fno-narrow`.

| Gap | Reproducer | Cause |
|---|---|---|
| S3p5ax280-digraph | gaps/S3p5ax280-digraph.c (51, expected 307) | the raw text scan does not count the digraph braces `<%` `%>`, so depth is wrong. This is a hole in the NEW rule, but it is also wrong on the parent. |
| S3p5ax281-trigraph | gaps/S3p5ax281-trigraph.c (51, expected 307) | same hole with trigraphs; clang needs `-trigraphs`, so the expected value is manual |
| S3p5ax282-constfold | gaps/S3p5ax282-constfold.c (44 vs 300) | const-folded dependencies (enum constant, `const int e=300`, never-modified `int e=300`) are trusted: `is_const_value` returns 0, and an unresolved `find_local` is trusted too, although the value is wide |
| S3p5ax283-regdowhile | gaps/S3p5ax283-regdowhile.c (45 vs 301) | the own-narrowing of a `register` scalar misses a write inside a do/while body |
| S3p5ax284-arrescape | gaps/S3p5ax284-arrescape.c (45 vs 301) | the own-narrowing of an array misses an `&eb[1]` escape in a nested declaration initializer |
| S3p5ax285-commawrite | gaps/S3p5ax285-commawrite.c (45 vs 301) | the own-narrowing of an array misses a write inside a comma expression |

S3p5ax282 is the most visible: `enum {K=300}; a[0]=K;` stores 44. S3p5ax280 and S3p5ax281 could be closed in the new scan by counting `<%` `%>` (and trigraph braces).

## Not covered
- `deadcode.sh` run.
- A full rgsplit of the newly generated corpora; only the existing corpora, extra/ and the worker's runs were used.
- Exhaustive K&R, for-init, name-shadowing and `s.e` hunts. Only a few shapes were tried, and none looked wrong.

VERDICT: NON-BLOCKING ONLY
- gaps/S3p5ax280-digraph.c … gaps/S3p5ax285-commawrite.c: `sh /home/dave/dcc-plan/probe/S3p5a/cr/pr.sh <file>` (copy to an 8.3 name first)
