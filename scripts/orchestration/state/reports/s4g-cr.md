VERDICT: BLOCKING

# S4g adversarial review (hunt)

NEW = s4g-step at fd93b383, PARENT = s4g-parent at 51799b8d. Everything under
"Blocking" was reproduced on both the first head reviewed and on fd93b383, except the
scratch-copy fixes, which were tried on the first head only.

## Blocking

### B1. A constant stored in a frame member leaves its push on the stack (wrong value, stack leak, crash)

Unoptimized and optimized output are both wrong. PARENT is right.

```c
#include <stdio.h>
struct S { int a; int b; };
unsigned f(unsigned char *p,int n){ struct S s={0,1}; unsigned r=0; while(n--){ r+=(unsigned)(*p*3+r)%7+(s.a=2, s.b)+s.a; } return r; }
int main(void){ unsigned char o=3; printf("%u %u\n",f(&o,1),f(&o,3)); return 0; }
```
Expected `5 14`, NEW `5 15`, PARENT `5 14`.

The loop body holds `push hl` (the `% 7` result), `ld hl,2 / push hl`, `ld (ix-4),2 /
ld (ix-3),0`, and the next `pop hl` takes the 2 instead of the remainder.
Without a value waiting on the stack the push just leaks, 2 bytes per iteration:

```c
#include <stdio.h>
struct S { int a; int b; };
int f(int *p, int n){ struct S s={0,1}; int r=0; while(n--){ s.b=*p; s.a=2; r=s.a+s.b; } return r; }
int main(void){ int o=3,i,r=0; for(i=0;i<3;i++) r+=f(&o,32000); printf("%d\n",r); return 0; }
```
Expected `15`, NEW prints nothing (the stack runs over the program), PARENT `15`.
With 28000 iterations and a 20000 byte malloc block, 14742 heap bytes are
overwritten (0 in PARENT):

```c
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
struct S { int16_t a; int16_t b[4]; }; struct S g;
unsigned f(struct S *q,unsigned n){ struct S s={0,{1,2,3,4}}; struct S *p=&s; unsigned r=0; if(n==5) p=&g; while(n--){ *q=*p; s.a=2; r+=q->a+s.a; } return r; }
int main(void){ struct S o; unsigned i,bad=0; unsigned char *h=malloc(20000); if(!h) return 1; memset(h,0x55,20000); printf("%u\n",f(&o,28000u)&0xffffu); for(i=0;i<20000;i++) if(h[i]!=0x55) bad++; printf("%u\n",bad); free(h); return 0; }
```

The unmatched push is in the output for 20 of the repo's own tests (70 places,
none in PARENT), among them tcalb11, ttdgrid, tnarwin2, tflddecl and tgmtime.
I did not run the suite at fd93b383. A leak only shows when a value is waiting on the
stack or a loop runs long, so do not rely on the suite to catch it.

Cause: `mir_emit_frame_store` (dcc_mir_spilled_cfg.c:32990), constant case at line
33000. It clears `mir_forwarded_hl_value` but not a pending
`mir_forwarded_stack_value`. `mir_can_forward_stack_to_indirect_store_value` (17201)
agrees to push a nonzero 2-byte constant for the store that follows. Seen for 2-byte
members and array elements; 1- and 4-byte ones and bit-fields were right. In a scratch
copy, popping the pending value in that case fixed every B1 program.
Not pushing the constant at all would be the better fix.

### B2. dccpeep deletes live stores to members that a pointer reads

Only with dccpeep. PARENT is right because it stored members through HL. NEW stores
them through (ix+d), where `pass_elim_dead_ix_stores` (dccpeep.c:468) sees them, and
its escape analysis has two holes.

a) `ldir` is not a read. `may_access_escaped_frame` (443) knows calls and `(hl)` only.
```c
#include <stdio.h>
struct S { int a; int b[4]; };
struct S g;
int f(struct S *q,int n){ struct S s={0,{1,2,3,4}}; struct S *p=&s; if(n>5) p=&g; s.a=n; *q=*p; s.a=2; return q->a*10+s.a+p->a; }
int main(void){ struct S o; printf("%d\n",f(&o,3)); return 0; }
```
Expected `34`, NEW `4`, PARENT `34`. `s.a=n` is gone.

b) An address taken later in the text but earlier in time, through a loop.
`escaped_from` only falls when the scan reaches the address.
```c
#include <stdio.h>
int g=100;
int f(int n){ struct { int a,b; } s={0,0}; int *p=&g; int i,r=0; for(i=0;i<n;i++){ s.a=i+5; r+=*p; s.a=0; p=&s.a; } return r+s.a; }
int main(void){ printf("%d\n",f(4)); return 0; }
```
Expected `121`, NEW `100`, PARENT `121`. Arrays and unions fail the same way.
A plain `int` instead of the member fails in PARENT too (gaps/S4gx03).

In a scratch copy, treating ldi/ldd/ldir/lddr as an access and taking the lowest
escaped offset of the whole function up front fixed all seven B2 programs.

### B3. dccpeep deletes stores to volatile members and array elements

```c
void put(void){ volatile struct { unsigned char a; int w; } s; s.a=1; s.a=2; s.w=3; s.w=4; }
void arr(int n){ volatile unsigned char b[3]; b[1]=n; b[1]|=0x10; b[1]=0; }
```
NEW keeps none of the four stores of `put`, and of the three of `arr` only the first.
PARENT keeps them all. Same pass as B2: it ignores `;@dcc.volatile-local`.
Volatile scalars were already lost in PARENT (gaps/S4gx04). setjmp/longjmp with
volatile members was right, so this shows only in the number of accesses.

## Non-blocking (old, same in PARENT)

- gaps/S4gx01: `(i=1, m[i])[2]` with a two-dimensional `m` is rejected (DCC-E1002).
- gaps/S4gx02: `{ extern int f(int); f(2); }` inside the scope of a local `f` is rejected (DCC-E0808).
- gaps/S4gx03: hole (b) of B2 for a scalar local.
- gaps/S4gx04: volatile scalar stores are deleted.
- gaps/S4gx05: `p = (i=0, b)` with an array `b` is rejected (DCC-E0920). The new
  comma typing covers `*(i=0, b)` but not this assignment.

## What held

On fd93b383:
- Kernel views: 48 test files with a recorded function, each changed four ways
  (unrelated structs added in front, string contents, swapped int declarations,
  changed literals). Adding structs never lost a record. In all 157 variants where
  a record still fired, output matched the same build with the records turned off.
- `mir_value_needs_no_slot`: 2 programs with 17 functions on unsigned bytes read by
  the next operation, stored again, shadowed, in loops, switches and recursion.
- Prototype parameters hiding typedefs, block prototypes, struct calls assigned to
  shadowing locals, comma pointers in conditions and conditionals.
- Compile time: 35, 70 and 140 byte blocks in one function take the same time as in
  PARENT, within noise. 280 blocks exceed the size limit in both.

Only on the first head (the scratch folder was lost in the reboot; not repeated):
- About 270 valid random programs in three groups, with and without dccpeep: frame
  structs, unions and bit-fields at offsets around -128; pointers moved between frame
  objects with struct copies; shadowed names of different types. No difference came
  from the new code, and none of them hit B1 or B2.
- About 45 hand-written programs: bit-fields, byte and high-byte narrowing, constant
  shifts 0-15, word-sized returns, unnamed structs, VLAs with goto, labels and members
  named like locals, declarator order, setjmp with volatile members.
- The same programs with -fno-narrow, -fstack-check, -g, -gline and combinations.
- Size and cycles of 104 programs: none larger, the worst 0.02% slower.
- The gaps folder: no file that PARENT handled fails; seven now pass.

Host side: AddressSanitizer cannot start under the memory limit, so the programs run
on fd93b383 were compared with a clang build using UBSan only.
