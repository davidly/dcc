# Two old faults found by the review of the rows: BUG-386 and BUG-387

Commits 245b4ebf and "Keep a global in BC across what does not read BC", branch `types-old-faults`, parent 4a3fb49f. Both are wrong on main without rows, and block landing 2b (`types2b.md`), which is parked.

| Bug | What | Cause | Fix |
| --- | --- | --- | --- |
| 386 | `int *p = *&n; *p` read an address | The address kept the mark "whole array" that `&n` sets | `*` takes the mark off |
| 387 | A string address was lost after a global tested three times in a row | `pass_cache_global_word_reload` in dccpeep used BC without asking if it was free | It asks, by one data flow over the file for each run of the pass |

The question needed two more runtime calls that dccpeep did not know, `__scf` and `__pchr`. Without them `adaint` and `fint` lost the cache.
With them `attnc11`, `na` and `snake` get it too. The first version walked the function once per group and doubled the time of dccpeep on a
long function; the data flow costs nothing that can be measured. Both give the same answer at all 27 places in the tests.

## Checks

- Matrix `repro-s6/types/landing2/ab.py` against clang: 1050 programs of `*&n` (216 repaired) and 288 of nested `?:` (64 repaired), none
  wrong. 68 programs with an inlined row parameter are wrong on both; they are BUG-299, which 2b repairs.
- Compiler output of 1372 files: unchanged. After dccpeep only `attnc11`, `na` and `snake` differ.
- Suite: no regression in cycles or size.
- Compile-time scaling twice: equal to the parent within 2%, for dcc and dccpeep.
- Proof 9 of 9 (`typesold-proof.md`), no performance row raised, dead code 2. The compiler output differs only for the new test `tarrderf`.
- Sanitizers: 7630 compiles, nothing found. Census (`ast-coverage-typesold/`): 520 repair events, 97.5% repair-free, as before.
- The checks above were run again on the second commit: suite, native, scaling twice, proof 9 of 9, 7635 sanitizer compiles, census. After the
  second look one name left the list (`bhlf`); the output of dccpeep for all 958 tests stayed the same, with `-Ot` and `-Os`.

## Review (`typesold-review.md`)

| # | Finding | Weight | What was done |
| --- | --- | --- | --- |
| 1 | A variable shift or a call for long arithmetic counted as a read of BC, so programs lost the cache | blocking | A list of 109 runtime entries that do not read BC, made from DCCRTL.MAC and checked by the reviewer with a tracer of their own; `djnz` |
| 2 | A `__fastcall` function of the program named `_pchr` lost its argument (`_real` did on main too) | blocking | A name that the program declares `__fastcall` is never taken for the runtime |
| 3 | dccpeep takes up to 2.6 times as long for blocks chained by backward `goto` | not blocking | Left; the 256 labels of a function bound it |
| 4 | Forms wrong on main too: `(int *)&n`, `*(p = &n)`, `*&` of a literal or VLA, `strcpy` with `?:` | not blocking | Repaired on branch `types-rows` (BUG-389 and `tarrcast.c`) |
| 5 | `bhlf` reads C | not blocking | Taken off the list |

Second look: NON-BLOCKING. Test for findings 1 and 2: `tests/tbcfree.c`.
