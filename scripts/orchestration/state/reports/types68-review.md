ea0a2a31 (landing 6, sizeof): NON-BLOCKING ONLY
4fd2bcc4 (landing 8, address cache), now ef6a8f60: NON-BLOCKING ONLY, no findings in the code

The stack was rebased by its owner during this review. ea0a2a31 is unchanged in it. Landing 8 is now
ef6a8f60 with the same `git patch-id` as 4fd2bcc4, so its verdict carries over. All measurements were made on
4fd2bcc4 and its parent 002c5cc7; the source changes that the rebase brought to landing 7 (dcc_expr.c,
dcc_func.c, dcc_global_init.c, dcc_mir.c) were NOT reviewed.

# ea0a2a31, compared with ea1105c1

The first report had no blocking point. Its four findings:

| Finding | State |
|---|---|
| Exponential time for nested names of unknown size | Fixed for well-formed names up to the 255 levels tried; see 1 and 2 for what is left |
| Cubic time for valid nesting | Still there, documented in the comment; see 3 |
| `field_defs_same` compared 4 dimensions | Fixed (loops to `dim_count`, which is compared first) |
| tsizety.c read byte 69; CHANGELOG said too much | Both fixed |

Findings, none of them in the parent b7c28776, all only compile time:

1. Exponential time when a syntax error sits inside nested names of unknown size. `E(0)` is `2 3`, `E(n)` is
   `sizeof(char(*[])[E(n-1)])`, in `unsigned x = E(n);`. Both compilers give DCC-E1106.

   | Levels | change | parent |
   |---|---|---|
   | 12 | 0.03 s | 0.01 s |
   | 16 | 0.25 s | 0.01 s |
   | 20 | 3.8 s | 0.02 s |
   | 24 | over 30 s | 0.04 s |

   About a factor of 2 per level. With a known outer length (`char(*[2])[...]`) it stays at 0.01 s.
   Likely cause (from reading, not traced): the name does not end at `)`, so the look-ahead result is dropped,
   the lexer goes back to the start, and the bound is read again at each level. Only invalid C reaches it.
2. The same names with a valid inner bound (`2`) take 1.6 s at 255 levels, but over 30 s at 300, where the parent
   refuses them in 0.1-0.2 s (E0401 or E0604). Probably cause 1, with the nesting limit as the error.
3. Cubic time on valid deep nesting: 1.5-1.9 s at 199 levels, parent 0.01-0.03 s. Irrelevant for real programs.

Checks:
- Corpus (tests/*.c, tests/*/*.c, plain and -g) against the parent: 2524 equal, 6 different, and these are only
  tsizety.c, tbug390.c and tbug445.c, as intended.
- 6000 random one-expression programs (names, members, `&`, compound literals, type names, nested sizeof in bounds)
  against clang --target=msp430: clang refused 1588, both dcc refused 1769. Of the other 2643, the change is right in
  2638, and 274 of these were wrong in the parent. No program is right in the parent and wrong or refused in the change.
  The 5 left are equal in both trees and use `sizeof` of a function type, a GNU extension, so they are no fault.
- ASan+UBSan build over tests/*.c with -g: 1011 files, no report.

# 4fd2bcc4 / ef6a8f60, compared with its parent

No difference in the assembly, the messages or the return code, in the modes plain, -g, -gline, -fstack-check,
-fno-narrow and -c -g:
- Corpus: 6228 equal, 1362 refused alike, 0 different.
- Random frames, 10715 compilations (about 1785 programs; stopped early for time), all accepted and equal. They mix
  2-28 arrays per block, sizes around 128 bytes, equal names in sibling and nested scopes, VLAs, static, struct and
  typedef arrays, exec/execv calls (also dead ones, in sizeof, and a hidden `exec`), 110-140 identifiers, unused arrays.
- Hand-written execv callers with one array of 59-65 and 124-129 bytes: 90 compilations equal.
- ASan+UBSan build over tests/*.c and 400 of the random programs: 1414 files, no report.

By reading: `local_size + 2 > 128` is the old test, and the old code reserved the slot also when its 16-entry table was
full, so dropping the table cannot move a frame.

Note, not a fault: `scripts/orchestration/docs/ast-binding-plan.md:861` and `state/reports/S1-design.md:49` still name the
deleted function and `#addrcache`.

# Method

Snapshots of the built binaries, and builds from `git archive` in a scratch folder. The scratch folder was in the
session folder, not /tmp/rev68, and is deleted. Nothing was changed in a worktree (the modified src/dcc/dcc_func.c in
~/dcc-wt/stk is not from this review).
