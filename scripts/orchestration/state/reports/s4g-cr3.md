# S4g third hunt review: head 2e2bc463 against 51799b8d

**Verdict: NON-BLOCKING ONLY.** C1, C2 and N1 are fixed. No program gave a wrong result, a new rejection or a crash. One regression in how often volatile reads are done was found (V1); no wrong result could be shown for it.

## Finding

### V1 (NON-BLOCKING, partly new): dccpeep reads a volatile frame member fewer times than the program does
Reproducer: `/home/dave/dcc-plan/gaps/S4gx07-volatile-reads-merged.c`

    struct V { volatile unsigned char r; volatile unsigned w; };
    extern void reg(void *);
    int m1(void) { struct V s; reg(&s); return s.w - s.w; }          /* new: one read of w; the parent reads twice */
    int s1(void) { volatile unsigned w; reg((void *)&w); return w - w; }  /* old: one read in both trees */

- The compiler output (`.mac`) is right. dccpeep drops the second read. The object is inside `;@dcc.volatile-local`.
- `dup_ix_load_reg_copy` (dccpeep.c, near 14134) turns the second `ld e,(ix-2)`/`ld d,(ix-1)` into a register copy.
- `pass_a_tracks_ix_byte` (dccpeep.c, near 13060) replaces a read directly after a store by the stored value: `s.f=3; s.h=7; return s.f+s.f+s.h+s.h;` on volatile bit-fields goes from 12 byte reads to 10.
- Neither rewrite respects the volatile note. The parent has the same defect for scalars. Members are newly affected because S4g reads them through `(ix-d)` instead of `(hl)`.
- It matters only when an interrupt routine changes the object between the two accesses. All polling loops I tried still read on every pass, and all stores are kept.
- By the letter this is a regression against the parent for members, so whether it holds the landing is the coordinator's decision. I rated it non-blocking because the result is one the standard machine without interrupts also gives, and scalars already behave this way.

## Old defect, both trees
- A `static inline` function that calls its function-pointer parameter stops with "MIR emission is required": `/home/dave/dcc-plan/gaps/S4gx06-inline-function-pointer-parameter.c`.

## What held
- **C1, C2 stores:** 40 functions keep every volatile store. They cover members, nested, arrays, unions, anonymous, typedef'd types, struct parameters, bit-fields, casts, shadowed blocks, inline functions, large frames, VLA, and functions that save IY. Checked by default and with -Os, -Ot, -fstack-check, -g, -gline, -fno-narrow. The earlier reproducers pass in 8 option sets. A new setjmp/longjmp program with volatile members, in locals and parameters of functions under IY pressure, passes with and without dccpeep and in 8 option sets.
- **N1:** on the two reproducer shapes at 50 to 400 lines, `solve_liveness` runs at most one time more than in the parent and no longer grows with the matches. (The 55/105 runs at 50/100 `if` lines are in the parent too.) The independence claim holds by reasoning: DE is dead after every match, so an edit cannot make it live at an earlier one, and editing last to first keeps the indexes valid. The N1 correctness programs pass in both modes.
- **ast_called_symbol:** about 60 functions match clang, with and without dccpeep and in 8 option sets. Hiding by parameter, local, static, nested block, `for` variable and switch block; inline functions whose callee is hidden at the call; recursion; library names (`exit`, `strlen`, `memcpy`, `printf`, `abs`, `strcmp`); results of type struct, struct pointer, long, float, void, signed and unsigned char; `f().x`, `sizeof f()`; globals changed by the hiding function inside loops. At least 12 of these are rejected by the parent. The one rejection, a block-scope `extern` function over a hiding local, is the BUG-272 family and is in the parent.
- **Random programs, 270 against clang (UBSan):** 150 general, 120 with volatile scalar and bit-field members plus hiding function pointers. All match with and without dccpeep; 100 of them also in 8 option sets.
- **Size and cycles against the parent:** general set, 30 programs measured: cycles -0.72%, size -4.45%, none slower. Volatile and hiding set, 16 measured: cycles -0.75%, size -3.79%, none slower, largest size growth 1.2%. The 24 others of the 70 tried were not measured because one tree did not build them; the new tree builds all of them (the clang runs), so it is the parent that rejects them.
- **Compile time:** many structs, wide structs, nested structs, many hiding blocks, many calls: equal to the parent within noise.

## Not run
- The repository test suite, `scripts/rpy.sh` and `check-compile-scaling.py` (this review builds nothing).
- The volatile array members `c` and `w` in the random set: clang rejects the pointers the generator takes to them, so they were made non-volatile. The hand-written programs cover volatile arrays.
- Volatile objects changed by a real interrupt, and real CP/M hardware (ntvcm only).
- Volatile reads were counted with default options only, for 15 functions. V1 was not searched for beyond them.
