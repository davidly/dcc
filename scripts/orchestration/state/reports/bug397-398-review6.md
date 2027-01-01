VERDICT: BLOCKING

Reviewed: 7d52535c and 50ec7d0b (`df821d10..50ec7d0b`), branch b397 against parent b397p (710e615c).
Work: `v6/` (generators ga..ge.py, hand cases h/, k/, nn/, z/; patched compiler fx/).

# BLOCKING

## B15: `-g` rejects every function that keeps a row length (7d52535c)

`v6/b15.c`:

    #include <stdio.h>
    static int f(int n, int p[][n]) { int r = p[1][1]; if (r == n) ++r; return r; }
    static int a[3][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 } };
    int main(void) { printf("%d\n", f(4, a)); return 0; }

| | no `-g` | `-g` |
|---|---|---|
| clang | 6 | |
| parent | 6 | 6 |
| branch | 6 | `dcc: fatal: MIR emission is required` |

- `-gline` is fine. `tests/trowlen.c`, the branch's own new test, also fails to build with `-g`.
- This example does not even change n (see N17). `v6/t/g1.c` is one that does.
- 13 of the hand cases in `v6/h` were right on the parent with `-g` and are rejected now.

Cause: `reserve_row_length_copies` makes the local with `add_local_alloc`, and `ast_capture_copy`
(dcc_ast_capture.c) stores to it, but it is never passed to `mir_note_declared_symbol`. Without `-g`
it is found through `mir.objects[]`. With `-g`, `mir_object_eligible` returns 0, so
`mir_scalar_memory_location` finds nothing. The MIR report says
`unresolved-memory ... opcode=store name=#row0.0 object=-1`.

Fix (tried in fx): call `mir_note_declared_symbol(to);` in `ast_capture_copy`, before
`mir_capture_discarded_expr(n)`. With it:
- b15.c is right with `-g`.
- trowlen, tinlres, tinlconv, tinladr, tvlastep and tinlvrow match their baselines with `-g`.
- In 200 random area 1 programs, the 198 valid ones match clang with `-g`. The `h` failures left are
  the ones that also fail without `-g`.

Please add a `-g` build of trowlen to the tests. I did not run the full suite or prepush on fx.

# NOTES

## N17: the token scan sees changes that are not there (small slowdown, new)

In `if (x == n) ++c;` the tokens `n ) ++` are read as `(n)++`. `(x) & n` can be read as `&n` in the
same way. The function then gets a copy it does not need. The result is right, but slower.
Peep cycles:

| program | parent | branch | |
|---|---|---|---|
| z1: count `p[i][j] == n`, `++c` | 932,469 | 958,069 | +2.7% |
| z4: matrix multiply, `if (s > n) ++s;` | 2,300,551 | 2,434,375 | +5.8% |
| z6: `(c & 3) & n` | 466,776 | 473,556 | +1.5% |
| z2, z5: same as z1, z4 with `c++`, `s++` | | | same |

.COM sizes are the same. z3, which really changes n, is 2.4% slower; that is the price of the fix.

I call this a NOTE because it needs one statement shape in a function with a row parameter. If you
count matrix code as ordinary code, treat it as part of the blocking fix.

Fix (tried in fx, `tokens_may_change`): after `name )`, count `++`/`--` only if the next token is
neither an identifier nor `(`. `(n)++` can never be followed by those. z1 and z4 return to the
parent's cycles, and set A and `h` give the same results as before. z6 needs the same idea for `&`
after `)`, which I did not try.

## Old bugs, the same in both trees

| id | program | clang | parent | branch |
|---|---|---|---|---|
| N18 | `nn/nb1.c` | 65 | 69 | 69 |
| N18 | `nn/nb2.c` | 64 | 65 | 65 |
| N18 | `h/bloc.c` | compiles | undeclared identifier 'm' | same |
| N19 | `nn/nb3.c` | 6 | MIR emission is required | same |

N18, bounds of an inner prototype are evaluated as the function's own:

    nb1: I f(I n, I p[][n], I k[n++]) { I h(I n, I z[n += 5]); return p[1][1] * 10 + n; }
    nb2: I f(I n, I p[][n], I (*h)(I n, I q[n++])) { return p[1][1] * 10 + n; }

- Cause (from reading): `declare_function_declarator` and `parse_block_funcptr_declarator` restore
  `param_vla_bound_count`, but not the overwritten entries of `param_vla_bound_states[]`. nb2 records
  the bound of a nested prototype in the same list.
- Proposed fix, not tried: do not record bounds inside a nested or block-scope prototype.

N19, a row length that is a global:

    static int16_t gn = 4;
    int16_t f(int16_t p[][gn]) { return p[1][1]; }

- Loud, so harmless. It could use the new copy: take `gn` at entry.

Also rejected in both trees: `p[][(n)]`, a parameter `(*p)[n]`, the cast `(I(*)[n])p`, and `_Generic`
as an lvalue (`_Generic(0, int: n, default: o) = 1`, `&_Generic(...)`, `--_Generic(...)`).
`tokens_may_change` would miss the last group, so it must be extended if they are ever accepted.

# Clean

7,700 random programs, each compared with clang on both trees, peep and nopeep. No program was right
on the parent and wrong or rejected on the branch.

| area | programs | wrong or rejected on the parent, right now |
|---|---|---|
| 1 row length | 1,200 | 835 |
| 2 untyped PHI | 1,200 | 71 |
| 3 sizeof and comma | 900 | 152 |
| 4 inline local slots | 2,100 | 171 |
| 5 pointers to structs in the frame | 2,300 | 76 |

- Some mismatches with clang remain, always the same in both trees. I looked at samples, not at all
  of them. Those were host artefacts (`sizeof(int)`, 64-bit long, pointer width, struct layout) or
  undefined behaviour (float to integer out of range).
- `-g` on 200 programs each of areas 2 to 5: no regression (12 wrong in both trees).
- Area 1 covers ANSI and K&R definitions, prototypes first, inline, all types of n including
  volatile, register and const, one to three row parameters, side effects in bounds, goto, switch and
  nesting. By hand: macros, `#line`, `#pragma`, `#asm`, strings with braces, `_Alignas`, setjmp,
  recursion, ten bounds, and bodies of 150 branches. I found no missed change of n.
- Area 4, the pointer exemption: looks safe both ways. Checked pointer to int, int to pointer, struct
  and byte pointers, long and float slots, and pointer compares across 0x8000. Inlined and real calls
  agree in all programs of areas 2 to 4 that I compared (3,800); the parent differed in 76 of 900.
- Area 5: peep and nopeep agree everywhere on the branch. I found no lost store or load.
- Compile time: 11 shapes, 100 to 1,600 items, grow alike in both trees. A function that gets a copy
  costs more (0.23 s against 0.09 s at 400 statements); 1,600 small functions take 0.45 s against
  0.35 s. Both are linear.

# Faster or smaller Z80

Counted from instruction timings, not measured.

1. z1 `cnt`, `p[i][j]` with a copy: p is pushed before `call __mulu` and popped after it. Load p after
   the call, as the parent does: saves `push hl`/`pop hl`, 21 cycles and 2 bytes per access.
2. z1: `i * n` is multiplied again in every inner pass. Hoist it, or step a row pointer by 2n: saves
   a whole `__mulu` call per pass. This is the largest gain here.
3. `h/nest3.c`: `push hl; ld l,(ix+4); ld h,(ix+5); add hl,hl; ex de,hl; pop hl; add hl,de` (85
   cycles, 11 bytes) -> `ld e,(ix+4); ld d,(ix+5); add hl,de; add hl,de` (60 cycles, 8 bytes).
4. `h/nest3.c`: four `dec sp` reserve a frame that nothing uses: 24 cycles and 4 bytes, plus
   `ld sp,ix` (10 cycles, 2 bytes).
5. `h/adr.c`, `&n`: `push ix; pop hl; ld de,4; add hl,de` (46 cycles, 7 bytes) -> `ld hl,N; add hl,sp`
   (21 cycles, 4 bytes) where the stack depth is known.
6. `h/uc.c`: an unsigned char copy is stored to (ix-3) and loaded again. Keep it in E: saves 38
   cycles and 6 bytes, and the frame byte.
