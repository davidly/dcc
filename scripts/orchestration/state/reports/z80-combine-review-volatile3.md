BLOCKING

# Third review of z80-combine: 8a70ffed (base of the branch d193c4c3)

R1's own forms are fixed. Two sources of a pointer to volatile still lose the qualifier inside dcc, so the global is
not listed and dccpeep drops accesses that the base keeps. Reproducer for both: `v4/r2.c`; trace: `r2t.py`.

    volatile long *lp; long l, la, lb; int h[2], a, b;
    static inline long rl(volatile long p[]) { return p[0]; }
    static inline int rd(volatile int p[]) { return p[1]; }
    void f1(void) { la = rl(&l); lb = rl(&l); }                 /* R2 */
    void f2(void) { a = rd(h) + 1; b = rd(h); }                 /* R2 */
    void f3(void) { la = *(lp = &l); lb = *(lp = &l) & 1; }     /* R3 */

Reads in one run of the three functions, from the ntvcm trace (`l` includes one read of its address range that all
builds share):

| bytes | base | branch dcc, no dccpeep | branch |
|---|---|---|---|
| h+2, h+3 | 2, 2 | 2, 2 | 1, 1 |
| l+0, l+1, l+2, l+3 | 5, 4, 4, 4 | 5, 4, 4, 4 | 4, 3, 3, 3 |

clang -Os keeps every load. No `;@dcc.volatile-global _l` or `_h` is written. The values printed are right; what is
lost is the access. The remark in review2.md about the strict C17 reading applies here too.

## Blocking

### R2. Array parameter of an inlined function: `volatile T p[]`
In f1 the second call reads nothing: `ld de,(_l) / ld hl,(_l+2)`, then both pairs are stored twice. In f2 the second
read becomes `dec hl`.
Also lost: `volatile T p[3]`, `volatile T p[][2]`, a typedef of a volatile array, `volatile struct S p[]`.
Kept: `volatile T *p`, `volatile T (*p)[N]`, and K&R `volatile T p[]` in the one form tried.
Cause (read, not tested by a patch): parse_param_list() (dcc_func.c, about line 2199) stores the qualifier as
`is_volatile` of the parameter. When the array becomes a pointer it should move to `pointee_is_volatile` and bit 0
of the mask. So `inline_param_volatile_masks` is 0 and no cast is added.

### R3. The value of an assignment: `*(p = &g)`, `(p = a)[1]`, `(p = &s)->m`
Long and float: the second read is dropped. int: `*(p = &g) & 1` reads one byte, and a read after `+ 1` can become
`dec hl`. `p = &g; *p`, `q = p = &g; *q`, `*(p = g, p++)` and `*(p = g, p += 1)` are kept.
Likely cause: the value of the assignment is the right side (`&g`), which has no qualifier.
mir_pointer_volatile_mask() then returns 0 and the access never counts as volatile. Giving the assignment's value the
mask of its left side should fix it, as the cast and the inlined function result already do. Not tried.
R3 is rarer in real code than R2. By the definition given to me it is blocking too.

Both gaps were there before: for a plain pair of 16-bit reads the base already merges them (4 reads -> 2). The cases
above are the ones that the base keeps and the branch loses.

## Non-blocking
None found in this commit.

## What held
**Accesses** (forms.py, forms2-4.py, cpy.py; int16_t and int32_t, some uint8_t and float; four builds each, every read
and write of the object traced). Apart from R2 and R3 no access of the base is lost. Covered: static locals, members,
nested members, unions, PHI, `?:`, switch, loops, address right of `+`, integer casts, tables of pointers, pointer to
pointer, const pointers, three levels of inlining, shadowed names (local, static, parameter, block extern), bit-fields,
byte access to words, and struct copies of 1 to 12 bytes. In many inline forms the branch keeps reads the base lost.
**Added cast** (cst.py, 68 programs, `v5/`). 66 equal clang in base and branch, with and without dccpeep: ++, +=,
assignment to the parameter, &param, sizeof, ->, bit-fields, rows, pointees char/long/float/struct/pointer/_Bool/union,
side effects in the argument, null, recursion of the inline call, and leading volatile locals.
The other two are rejected by the base as well: `int (*volatile *p)(int)` and `_Generic` in an inline body.
**Work.** The marking visits at most 2^9 - 1 values for each volatile access, so it is linear in the accesses. Each
ADDRESS reached adds a name lookup (mir_declared_index, find_global). Above depth 8 it falls back to marking every
address in the function, once per function; that is safe. dcc time, base/branch in seconds, best of two:

| probe | size | base | branch |
|---|---|---|---|
| chained joins | 100 | 0.065 | 0.064 |
| loop with joins | 50 | 0.052 | 0.052 |
| deep `+` chains | 100 | 0.070 | 0.068 |
| inlined reads | 400 | 0.251 | 0.239 |
| one global per read | 200 | 0.068 | 0.069 |

Larger sizes of some probes ran faster in both trees, so they seem to take another path; I did not look into it.

## Z80 sequences seen (both trees unless noted)
- f1 in r2.c allocates 32 bytes of frame (`push ix ... ld sp,hl`) and never uses them. Dropping the frame saves
  about 17 bytes.
- `ld hl,_h+4 / ld a,(hl)` with HL dead afterwards: `ld a,(_h+4)` is 3 bytes/13 T instead of 4 bytes/17 T.

## Limits
About 370 small programs, more than the 200 asked for. Not run: the repository's test suite, prepush.py,
check-compile-scaling.py, sanitizer builds of dcc.
The `farr` forms in forms3.py and the output differences of `cint` and `isz` are faults of my tests (assignment to a
call; 64-bit pointers on the host).
