VERDICT: BLOCKING

# S4g second adversarial review

Tested: NEW = s4g-step at 9d9898e5, PARENT = s4g-parent at 51799b8d.
The verdict also covers a840da1e. I read `git diff 9d9898e5 a840da1e -- src`: it only
adds `< MAX_PROTO_PARAMS` (16, the array size) to seven reads of prototype types (the
message said six), so calls with up to 16 parameters behave as before. It fixes none of
the findings below. a840da1e itself was not built or run.

B1 and B2, S4gx03 and S4gx05 are fixed, with and without dccpeep. B3 is fixed for
volatile objects in ordinary frames, but not for the two cases below.

## Blocking (both are remaining cases of B3: dccpeep only, regressions)

### C1. Stores to a volatile member of a non-volatile local are still deleted

```c
struct V { volatile unsigned char r; unsigned char n; volatile unsigned w; };
void a3(void){ struct V s; s.r=201; s.r=202; s.n=1; s.r=203; }
void b8(struct V s){ s.r=201; s.r=202; }
void b6(void){ union { volatile unsigned char b[2]; unsigned w; } u; u.b[0]=201; u.b[0]=202; }
```
After dccpeep NEW has none of the 3, 2 and 2 volatile stores; PARENT has all of them. Same
with -Os and -Ot. Reads are folded too: `s.r=1; s.w=5; return s.r+s.r+s.w+s.w;` has no
memory access left in NEW, while PARENT still has the stores and reads.
Cause: the `volatile-local` note (dcc_mir_select.c, mir_end_function) looks at
`declared_is_volatile` only, which is 0 when just a member is volatile. The function is
even marked `frame-cacheable`. The accesses' own MIR_MEMORY_FLAG_VOLATILE, or the struct's
members, may be a better source.
A setjmp/longjmp program with such members gave the right values.

### C2. The volatile-local ranges are two bytes off when the function saves IY

```c
#include <stdio.h>
#include <stdint.h>
struct A { int16_t a,b,c; char d; }; struct A mk(int16_t x,int16_t y); typedef struct A (*F)(int16_t,int16_t); int16_t pr(int16_t a,int16_t b,int16_t c,int16_t d,int16_t e){ return a+b*2+c*3+d+e; }
int16_t f0(int16_t n){  volatile struct { int16_t a,b; } z; int16_t k[2]={1,2}; struct A x,y; F f=mk;  struct A *p=&x; int16_t r; x=f(n,4); y=f(n+1,5); { int16_t *q=k; z.a=201; z.a=202; z.b=1; z.a=2; k[1]=5; r=q[1]; k[1]=6; r+=q[1]*10; k[1]=7; } r+=pr(x.a,x.b,y.a,y.b,p->c); r+=pr(x.a,x.b,y.a,y.b,p->c); x=y; p=&y; *p=mk(8,9); while(n--) { x.a+=p->b; p->b=x.c; } return r+x.a+y.b+k[1]+z.a+z.b; }
int main(void){ printf("%d\n",(int)f0(5)); return 0; }
struct A mk(int16_t x,int16_t y){ struct A r={x,y,(int16_t)(x+y),1}; return r; }
```
(compile with -I<repo>). The note says `volatile-local -4:4`, but with `push iy` in the
prologue the struct is at ix-6..ix-3. dccpeep deletes both `ld (ix-6),201` and
`ld (ix-6),202`; PARENT keeps both. A volatile scalar at ix-7 noted as -5:1 also loses its
stores (PARENT loses scalars too).
Cause: the ranges are `declared_offsets`, without the shift that saving IY gives locals.
`frame-objects` and `frame-private` have the same slip. About 30 programs that looked for a
wrong value from that found none: an address outside every range makes everything above
it escape. A private object lying exactly between two escaped ones could still defeat
this by my reading. Not reproduced.

## Non-blocking

### N1. Quadratic dccpeep time in the `ld de,1..3 / add hl,de` rule (new)

`de_is_dead_from` (peep_pass_once.c) calls `peep_values_dead_after` when the straight-line
scan does not settle it. Each rewrite throws the analysis away, so liveness is solved
again for the whole function per match. This is the pattern AGENTS.md warns about.
One function with n lines `r+=k(p[1..3]);`, counts from a gprof build in scratch:

| n | solve_liveness, parent | NEW | peep_line_info, parent | NEW |
|---|---|---|---|---|
| 100 | 1 | 101 | 52971 | 825108 |
| 200 | 1 | 201 | 125554 | 3503423 |
| 400 | 1 | 401 | 250554 | 13726291 |

Work grows 4x per doubling in NEW and 2x in PARENT. User time at n=400 is 1.3 s against
0.15 s. With `if(p[1..3]) r++; else r+=n;` n=400 takes 5.3 s against 1.6 s (gprof build).
Repo tests hardly show it: tchess 1980 to 2016 solves, cint 7688 to 8432. Collecting the
matches first and applying them backwards would avoid it.

For dcc itself (many private structs, many accesses, an escaping struct, many functions)
I saw no clear slowdown, but those timings were noisy because other jobs were running, and
the largest inputs hit the size limit or another code path. `find_frame_store_facts` runs
once per function and pass.

### Still open, same in PARENT

gaps/S4gx01 and gaps/S4gx02 are still rejected.

## What held

- 180 random programs against clang (UBSan): structs, unions, bit-fields, volatile objects,
  pointers moved in loops, negative indexes, struct copies, struct arguments, inline
  functions, constant stores inside expressions. 100 ran with and without dccpeep, the
  other 80 in the eight option combinations below. No difference.
- Options: dccpeep -Os, dccpeep -Ot, stack check with and without dccpeep, -gline, -g with
  dccpeep, -fno-narrow with -Ot, and -gline + stack check + -fno-narrow with -Os.
- Attacks on frame-private: addresses reaching calls, phis, struct copies, returned structs,
  linked lists, saved globals, one-past-the-end pointers, parameters, recursion, inline
  functions, VLAs, setjmp, unions across ix-128. All right.
- Twelve volatile locals over several note lines, volatile parameters, a 200 byte array.
- `p = (i = 0, b)` with arrays, members, rows, strings, functions and `(void *)0`.
- Size and cycles against PARENT: 134 programs that both build. None larger, none more than
  0.02% slower. 56 more were left out because one of the two builds failed; the ones I
  looked at use comma forms that PARENT rejects.

## Not run

- The repo's test suite, the performance rows and scripts/check-compile-scaling.py.
- Exact kernels: only read (their own-layout rule), no program aimed at them.
- The 64-range and 400 character limits: read only.
- A build of a840da1e.
