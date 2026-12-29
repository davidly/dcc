CLEAN

Reviewed: branch s6-types at d10751b6 (one commit on fa29ae7d) against 7b7d199e. Scratch is in
~/dcc-wt/cr8-scratch. I found nothing that the parent gets right and the branch gets wrong or
rejects. The faults below are on both builds.

## The commit

- src/dcc/dcc_ast_build.c is identical to that of 9abb9942 (`git diff` is empty).
- Against 46e0dee2 it is the only file under src that differs (1 line in, 3 out).
- The finding of review 9 is gone: `sizeof q[1][0]` of `char (*q[2])[2]` is 2 again, also in a
  bound, in an enumerator and in a compound literal, as on the parent and in clang.
- The price is known and recorded: `sizeof t[1][0]` of `long *t[2]` is 2 again on both builds
  (BUG-351).

## Findings against the change

None.

## Wrong on both builds

The fault that review 9 gave as finding 2 (`int8_t a[a + 2]` reads the array and not the variable
it hides) is BUG-293; I missed that entry then. The other differences from clang were BUG-200,
318, 351 to 356, forms listed in the reviews before, the size of host int and pointers, and
values of the programs themselves that do not fit in 16 bits.

No wrong code that is not recorded was found. Three valid C99 forms are rejected by both builds
(DCC-E0401) and have no entry in compiler-bugs.md:

    struct B { int n; char s[]; };
    int f(int n) { char (*p)[n] = 0; return p == 0; }
    int f(int n) { return sizeof(char[n]); }

The first, a flexible array member, is called an intended omission in
docs/z88dk-regression-audit.md. The other two are types with a run-time bound outside a plain
array declaration; I do not know whether they are meant to be left out.

## Documents

- BUG-351: section, table row, reproducer and baseline are there and true; the reproducer prints
  `2 2` on both builds, peep on and off, and `4 1` in clang.
- The fixed-bug row, the CHANGELOG entry, the test, its baseline and its line in
  perf_baselines.csv are gone; nothing names tbug351 any more.
- 47 sections, 47 table rows, 47 reproducers, 47 baselines.
- BUG-293 describes the bound that reads the array it hides, and its reproducer fails on both.
- tbug334, 339, 341 to 347 and 350: the branch prints what clang prints, the baselines equal
  clang, and the parent fails each of them.

## Tested

- tab.py, the table of review 9 (100 declarators x 86 expressions, truth from clang for a
  16-bit target): 12 contexts, about 3000 valid cases each. No case is right on one build and
  wrong or rejected on the other. The 24 declarators with small rows, in seven contexts: the same.
- Hand-written programs of reviews 7 to 9 again: 147 files, among them copies of the 40
  known-bug reproducers that review 7 kept. None is right on the parent and wrong or
  rejected on the branch. 106 of them (without the reproducers and q/l.c) were also compared value
  by value, so that a known fault in a program could not hide a new one: no value is right on
  the parent and wrong on the branch.
- 7 new programs by hand (nh/b1.c to b7.c, 210 values), all right on the branch with peep on and
  off: enumerators and bounds that measure what they hide, up to four levels; sizeof of members,
  results of calls, rows, unions, string and compound literals; variable-length arrays and array
  parameters; static inline functions whose blocks reuse names of parameters, statics and
  globals; typedefs and tags that are hidden; goto into a block; loops.
- 2200 generated programs, new seeds:

| Set | Programs | Differ | Only branch accepts |
|---|---|---|---|
| sz.py 5001 | 500 | 29 | 74 |
| gsc3.py 5002 | 350 | 51 | 47 |
| gen_hid.py 5003 | 350 | 41 | 44 |
| gb2.py 5004 | 250 | 4 | 41 |
| sc.py 5005 | 300 | 70 | 0 |
| ph.py 5006 | 250 | 13 | 0 |
| nbt.py 5007 | 200 | 32 | 0 |

  All that differ or that only the branch accepts were run against clang, branch with peep on and
  off. 15 of sc.py were dropped by the host sanitizers; the rest are right on the branch, and
  none is rejected by the branch alone. 5 of gb2.py stop under DCC_BIND_AUDIT=1 only, with
  `type bound=33 live=2`, known and accepted.
- Compile time and options were not measured again: dcc_mir.c and dcc_mir_spilled_cfg.c are those
  of 46e0dee2, measured in review 8.
- Not done: the test suite, size and cycle checks.
