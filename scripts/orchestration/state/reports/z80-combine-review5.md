# Review 5: z80-combine part 2, final tree 512b2545 against bind/b397 (4f764247)

**Verdict: NON-BLOCKING ONLY.** R4 and R5 are fixed. No program was found that
is right on the parent and wrong, rejected, hanging or crashing now, and none
that the parent rejects and the branch compiles to a wrong value.

Paths below are relative to `~/dcc-wt/rev2bs/v5/h`.

## Notes

### N1. A volatile word load whose value is never used is still dropped (parent too)

    volatile int v; int k,n;
    void f(void){ int a=v; a=k; n=a; }      /* v4/dd.c */

dcc emits `ld hl,(_v)` / `ld hl,(_k)`; dccpeep leaves only the second, although
`_v` is listed as volatile. Same on parent and branch. The pattern is that of
`pass_elim_dead_reg16_reload()` (src/dccpeep/peep_pass_final.c:767), which deletes
the first of two adjacent loads of a pair with no volatile or memory check. I
identified it by reading, not by disabling it; other passes may also drop such
loads. A `peep_symbol_is_volatile` check covers `(nn)` loads only.

Also affected: `n=v&0;`, and one word of a long for `n=L&0;` / `(void)(L&1);`.

One form reads fewer bytes than the parent: `int a=(unsigned char)*(q=&g); a=k;
n=a;` (`dp/asg5/p.c`): 2 bytes unoptimized, 1 on the parent, 0 on the branch. The
parent was already wrong there, so this is not counted as blocking. No form was
found that is complete on the parent and incomplete on the branch. `dp.py` prints
the table. In the other direction, `L; L;` through an assigned pointer went from
0 to 2 of 4 words.

### N2. Spurious `;@dcc.volatile-global` in a program without volatile

When a caller's local has the name of a global used by an inlined function
(`tests/tinlcap4.c`, `v4/shd.c`, `v4/vm2.c`), that global is listed. Cause:
`if (node->bound_global) insn->memory_flags |= 1;` (src/dcc/dcc_mir.c:4975) uses
the volatile flag for a hidden global, and the new marking reads it as volatile.
Output is right; the cost is at most a missed join. So "no volatile, same .mac"
holds for every test source except this one, where only the marker line differs.

### N3. BUG-372 is worse than its entry says (same on parent and main)

An inlined `if (c) return 0; return k;` with a long or float result is silently
wrong: 4464 for 70000, float 0 or 16512 for 4 (`v4/fz.c`, `v4/fz2.c`). Without
`inline` it is right. The entry only mentions uint8_t; it deserves more priority.

## Checked

| Check | Result |
|---|---|
| v4 programs | right on both, or compile and pass dccpeep where there is no main |
| R5-like assignment forms (214 form/type rows, about 47 forms new) | accesses equal to unoptimized code |
| scripts/tests/test_volatile_globals.py | 2 tests OK |
| dcc output over tests/**/*.c, against parent | 929 sources without volatile identical; 217 rejected by both with the same message; 3 files differ, by marker lines only (tnestfp, tvolopt, tinlcap4) |
| integer constants cast to pointers | 66 same, 2 rejected by both; 50 more same as clang |
| random volatile programs, 400 seeds | output right; branch and parent dccpeep give the same trace on branch dcc output |
| random programs vs clang (no peep, peep, -Os), 450 seeds | 448 same, 2 undefined behaviour |
| other random programs (default, -Os, stack check, no peep) | 160 same |
| declared volatile / cast / assigned / inlined, 120 seeds | no wrong output, no hang |
| ASan+UBSan build of dcc and dccpeep, 1150 programs | no report in 1146; 4 rejected by dcc (the example looked at is a faulty test of mine) |
| compile time | dcc equal; dccpeep 1.27 s against 0.83 s for 400 volatile `r+=*(p=g+i)`, same growth; equal without volatile |

Load joins: `combine_word_loads` and `combine_long_load` read every byte exactly
once; `combine_low_byte_load` and `reuse_stepped_pair` check the volatile list.
No merge, split or wrong result was found in them. Over-marking only disables
joins; no correctness effect was found. The depth limits (64 and 8) fall back to
the conservative answer.

Not run: the full test suite, prepush.py, check-compile-scaling.py, `-g` output.

## Z80 ideas (seen in v4/loc.c, not measured)

- `ld de,_k` directly before `ld (_k),hl` is useless when DE is not read.
- A 4-byte local frame is made with four `dec sp` where 2 bytes are used.
- `t1[sel]`: load `ld de,_t1` after `add hl,hl` instead of saving the base with
  `push hl` / `pop de`.
- In `v4/dd.c` the frame (`dec sp` twice, ix setup) stays although nothing uses it.
