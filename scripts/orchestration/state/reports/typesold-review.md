BLOCKING

Review of 245b4ebf (`~/dcc-wt/tyo`) against 4a3fb49f (`~/dcc-wt/typ`). Findings 1 and 2 block. Both are in dccpeep (BUG-387).
The change of the mark 1024 in dcc (BUG-386) gave no new wrong value and no new rejection.

All reproducers are in `/dev/shm/typesold-review/` (also printed here). A program FILE.c was built with, in the tree under test,
`./dccmake dcc-input=FILE.c dcc-output=T dcc-build-dir=DIR dcc-peep=true dcc-stack-check=true`, and run with `ntvcm -p T.COM` (cycles) or
`ntvcm -s:0 T.COM`. The host is `clang -std=gnu99 -fsigned-char`.

## 1. BLOCKING: programs become slower and larger, because BC is taken for live where it is free

`slow.c`:

```c
#include <stdio.h>
int g=3,n=1,x; unsigned u=500; long l=7;
void t(int k){ k=k+g; k=k^g; k=k+g; k=k^g; k=k+g; x=k; u=u>>n; }
int main(void){ int i; for(i=0;i<10;i++) t(i); printf("%d %u\n",x,u); return 0; }
```

| Program | Output (clang, parent, head) | Parent: bytes, cycles | Head: bytes, cycles |
| --- | --- | --- | --- |
| `slow.c` | `20 0`, all equal | 1792, 14903 | 1920, 16703 |
| `slow2.c`: `l=l*l;` in place of `u=u>>n;` | `20 500`, all equal | 2048, 44256 | 2176, 46016 |
| `slow.c` with `k=k+g; k=k^g;` 40 times | `169 0`, both trees (clang not run) | 2176, 29906 | 2688, 66086 |

.COM sizes are multiples of 128. In `t` the instructions grow from 45 to 54.

Cause: `peep_bc_live_after()` gives 3 for every instruction with unknown effects. `peep_effects.c` has no entry for `djnz`, so the loop
of a variable shift makes C live before `ld b,e`. `call __lmul` is unknown as well, and so are the other runtime calls that
`peep_value_effects()` does not list. The parent used BC there and was right. The lost cache also costs the later passes: in `slow.c` they no
longer keep `k` in registers. By stores of the cache, the same happens before calls for long, float and unsigned division, `strcat`,
`strchr`, `strncpy`, `memmove`, `strtol`, `toupper`, `isalpha`, `strstr`, `strrchr` and `fputs`. In the two shapes with few uses the loss of the cache
made the program slightly faster (40 to 245 cycles); it is slower with a chain of statements (`lmul`, `lshl`, `shl`, `shr` in `lose2.py`).
In the tests no program shows it, so the suite does not catch it.

Suggestion: `djnz` reads and writes B only. For each runtime entry, check in DCCRTL.MAC that BC is written or saved before it is read;
I did not make that list.

## 2. BLOCKING: `call __pchr` is taken for the runtime's putchar when it is a user `__fastcall` function

`pchr.c` (`putch.c` is the same with `putchar`):

```c
int printf(const char*,...);
extern int __fastcall _pchr(int a);
#asm
__pchr:
        inc hl
        ret
#endasm
signed char b[2]={65,2};
int main(void){ signed char c[2]; c[0]=b[0]; c[1]=b[1];
 int x=_pchr(c[0]); printf("%d\n",x); printf("%d\n",_pchr(c[1])); return 0; }
```

Expected `66 3` (two lines). Parent `66 3`, head `3 3`; without dccpeep both `66 3`. With two arguments (`add hl,de`, `_pchr(3,c[0])`,
`_pchr(c[0],c[1])`) parent `68 67`, head `5 130`. Clang has no `__fastcall`; the expected value is that of the code without dccpeep.

Cause: `peep_values_dead_after()` now ends every lifetime at `call __pchr`, so the load of L before the call is removed as dead. The file does
have the line `;@dcc.fastcall __pchr`, but the new comparison does not ask `name_is_listed(&fastcall_names, ...)`, as
`peep_call_uses_stack_args_only()` does for other names. `peep_bc_live_after()` has the same comparison.

- With `public __pchr` the linker refuses the program on both trees (defined twice), so the label must be private, as above.
- `call __real` has the same fault on both trees (`3 3`); it is old. The same guard repairs it.
- `__scf`: no wrong program found. A user `_scf` with a third argument in BC would be described wrongly, as `__scf` is said not to read BC. 900
  generated programs with 2 or 3 arguments gave the same text in both trees. The guard belongs there too.
- For the runtime itself the claims hold in DCCRTL.MAC: `__scf` writes B and C first and reads only DE and HL; `__pchr` starts with `pop bc` and
  takes its argument from the stack.

## 3. Not blocking: compile time of dccpeep

The data flow makes one sweep per block if the blocks stand in the reverse order of execution (`goto` to the block before). dccpeep, user time,
`sc3.py`: 125, 250, 500, 1000 such blocks in assembler 0.015, 0.038, 0.116, 0.417 s on the parent and 0.026, 0.082, 0.291, 1.087 s on the head.
Both grow about 4 times per doubling at the end, so the order is the same and the factor is up to 2.6. From C the 256 labels of a
function limit it (250 blocks: 0.038 and 0.082 s). With four more `x=x+g3;` in each block it is 0.86 and 3.05 s, but there finding 1 also
leaves 11843 lines in place of 6116, so not all of that is the data flow. Forward `goto`, nested loops, large data, `switch`, many functions and
many strings: at most 10 % slower.

## 4. Not blocking: faults that both trees have (int is 2 bytes; output on both trees, with dccpeep)

| File | Program | clang | parent and head |
| --- | --- | --- | --- |
| `cast.c` | `int n[4]={5,6,7,8}; int *p=(int*)&n;` `*p, p[1]` | `5 6` | `1927 6` |
| `cast2.c` | `int *p=*(int(*)[4])&n;` `*p, p[1]` | `5 6` | `-829 254` |
| `asg.c` | `int (*p)[4]; int *q=*(p=&n);` `*q, **p` | `5 5` | `1927 5` |
| `cl.c` | `int *p=*&(int[4]){5,6,7,8};` `*p, p[1]` | `5 6` | `-829 254` |
| `vla.c` | `int k=3; int v[k]; int *p=*&v; v[0]=9; v[1]=8;` `*p, p[1]` | `9 8` | `963 255` |
| `inl.c` | `static inline int f(int (*p)[4]){return (*p)[1];}` `f(&n)` | `6` | `254` |

`cast.c` and `asg.c` look like what is left of BUG-386: the pointer still reads an address. I take the mark 1024 to be still set there,
since the cast and the assignment do not go through `mir_lower_row()`; I did not trace it. `inl.c` may be BUG-299; not checked.
Valid programs that both trees reject: `*&"abc"`, `&"abc"` as `char (*)[4]`, `int (*p)[k]=&v` of a VLA, and `p=*&n;` as an assignment.

`s3.c`, wrong on both trees also without dccpeep (clang `1 ab`, both trees `1` and bytes that are not the string), cause not traced:

```c
#include <stdio.h>
#include <string.h>
int g=2,x; char buf[8]; char*gs="glob";
static int t(int k,char*s,int*p,int*q){ if(g&&g&&g) strcpy(buf+k,(g||g||g?s:gs)); x=((g||g||g))&3; return (x?(x?(x?1:1):2):3);}
int main(void){int r=0;r+=t(0,"ab",&x,&x);printf("%d %s\n",r,buf);return 0;}
```

## What was tested

- `rows.py`: `*&` and pointers to whole arrays, file, static and local scope. 171 written programs: 18 repaired, 75 right on both, 30 wrong on both, 45
  rejected by both, 3 rejected by clang. 1797 generated ones: 123 repaired, 1195 right on both, 218 wrong on both, 261 rejected by both. None got worse.
- `bc.py`: 460 random programs with globals tested three times, string addresses, `__fastcall` with three arguments, loops, `switch`, `goto`: none
  differs in result between the trees; 45 are wrong on both. In a sample of 120 of these the text of dccpeep differs for only 4, so the
  random programs reach the changed decision rarely.
- `osrun.py`: 100 of the programs on the head with `-Os`, `-Ot`, and `-Os -closed-program`: the same 5 wrong for each. The parent gets the same 5
  wrong as well (with the options of dccmake).
- `dir.py`, `dir2.py`: 420 directed programs (five triple tests, twelve uses, loops, `goto`, `switch`, `#asm` before and after the use): 420 right on both. 60
  more with `asm("nop")` are rejected by both.
- `corp.py`: 1374 files of the tests and probes, 1329 compile, on both trees the same ones. Compiler text differs only for `tarrderf`. dccpeep text
  with `-Ot` and `-Os`, each with and without `-closed-program`, differs for `attnc11`, `na`, `snake`, `tbccache` and `tarrderf`.
- Line numbers after edits: read, not only run. `moved` counts the lines of the earlier edits, segments do not overlap, and each store comes before its
  loads, so an edit makes BC live nowhere outside its own segment. No fault found.

## Not checked

- `-Os` against the parent by running the programs; the parent was compared by text only, for the corpus and 12 random programs.
- Functions at the end of the file and jumps between functions: only read (a line without a known successor counts as live).
- Whole functions written in `#asm` that hold a triple load of a global: only small ones without it were in the programs.
- The BC use of the runtime entries other than `__scf` and `__pchr`, which the repair of finding 1 needs.
- The test suite, `check-compile-scaling.py` and other hosts were not run, by the brief.

# Second look

NON-BLOCKING

Head b23a5896 against 4a3fb49f. Findings 1 and 2 are repaired. One name in `bc_free_entries` is wrong; no C program was found that it breaks.

## 5. Not blocking, please repair: `bhlf` reads C

`__bhlf` (DCCRTL.MAC, line 1112 on) is `bdoshl` with the function number in C and the argument in DE. It is only `call 5` and `ret`, so
C goes to the BDOS. The list says that it does not read BC. `__bdosf` and `__bhf`, with the same convention, are rightly missing.

`bhlf.m`, written by hand, `dccpeep -Ot bhlf.m out.m`:

```
	ld c,12
	ld hl,(_g)      ; three times, each with ld a,h / or l / jp z, L99
	...
	ld de,0
	call __bhlf
```

The head caches `g` in BC and deletes `ld c,12`, so the BDOS gets the low byte of `g` as function number. With `__bdosf` in the same text it does
not. The parent caches in both (BUG-387). dcc itself does not make this text: the general code for the call (`dcc_mir_spilled_cfg.c`,
`dcc_mir_homed_cfg.c`) ends with `ld c,l`, and the bdos driver loads C and DE directly before the call, so no global is loaded three times
between C and the call. 168 programs with `bdoshl` and triple tests in the arguments are right on both trees. A pass that moves the load of
C up would make it a wrong program. Repair: take `bhlf` out of the list and name it in the comment.

## The list

`taint.py` follows B and C from each entry through calls, jumps, the stack, `ix` frames, `exx` and moves to other registers, and reports each use
of the caller's value. It does not follow a stored pointer into the stack, except `(hl)` directly after `add hl,sp`.

- 108 of the 110 names, `faf`, `fsf`, `fmaf` and `fmadd` among them: no path reads the caller's B or C.
- `bhlf`: reads C, see above.
- `asfl`: reported only for `jp 0000h`. It does not return, so it is harmless.
- As a control, all eleven names that the comment gives as reading BC are reported.
- Order: the list equals its sorted copy and has no name twice. The search compares the whole name, so a prefix (`scf` and `scfx`, `fdf` and `fdiv`) cannot match.

## Rerun

| Program | Parent: bytes, cycles | Head: bytes, cycles |
| --- | --- | --- |
| `slow.c` | 1792, 14903 | 1792, 14903 |
| `slow2.c` | 2048, 44256 | 2048, 44256 |
| 80 statements | 2176, 29906 | 2176, 29906 |

- Finding 2, `user2.py`: `_pchr`, `putchar`, `_scf`, `_real` and `_foo` with one, two and three arguments are all right on the head. `_real`, wrong on the parent, is
  repaired.
- 41 library calls and operators after a chain of eight statements with the global: same bytes and cycles on both trees. `lose2.py`: only `u=u%7;`
  still loses the cache, in two shapes, and is 245 cycles faster for it.
- 120 new random programs (`bc.py`, seeds 1000 to 1119): 107 right and 13 wrong, the same on both trees. 180 directed programs (`dir.py`, `dir2.py`):
  171 right on both, 9 rejected by both.
- `djnz` in `peep_bc_live_after()`: right, it reads B, and leaving B live is on the safe side.

Not checked again: compile time, the corpus, `-Os`, and the suite.
