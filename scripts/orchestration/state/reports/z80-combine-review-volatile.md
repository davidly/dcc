BLOCKING

# Review of z80-combine, d21839d4 (parent) .. d800f915 (head)

Scope: volatile, labels, inline asm, debug records, -Os, idempotence, host time.
Scratch and reproducers: this directory (`a/`, `perf/`, `gen.py`, `volrun.py`, `locs.py`, `osgen.py`).

## Blocking

### B1. A 16-bit volatile read becomes an 8-bit read
`combine_low_byte_load` (peep_pass_values.c) turns `ld hl,(X) / ld a,l` into `ld a,(X)`. It checks only
the `;@dcc.volatile` line tag (`is_plain_load`), not `peep_symbol_is_volatile`.

    volatile int16_t v; static volatile int16_t sv;          (a/b1.c)
    int16_t m1(void){ return v & 1; }
    void m2(void){ while(!(sv & 0x80)); }

| | m1 | m2 |
|---|---|---|
| parent | `ld hl,(_v) / ld a,l` | `ld hl,(_Z0004) / ld a,l` |
| branch | `ld a,(_v)` | `ld a,(_Z0004)` |
| clang -Os (arm64) | 16-bit load | 16-bit load |

The high byte is never read: the width and number of accesses change. Also seen with `if (v & 4)`
and volatile struct members. Traced in ntvcm: parent reads v+0 and v+1, branch only v+0.
146 of 150 generated volatile programs (seeds 2000-2149) differ from the parent in their accesses.
Program output is the same in all 150. `*(volatile int16_t *)0x1234` was not affected in the forms tried.
Remedy: refuse when the operand's symbol is volatile (tried in a scratch copy).

### B2. Reads of a volatile member of a non-volatile struct vanish

    struct S{int16_t a; volatile int16_t b; volatile int32_t l;} s;     (a/b2.c)
    void t1(void){ g1 = s.b + 1; g2 = s.b; }
    void t2(void){ h1 = s.l; h2 = s.l; }

| | t1, reads of s.b | t2, reads of s.l |
|---|---|---|
| parent | 2 (`ld hl,(_s+2)` twice) | 2 (byte loads through HL) |
| branch | 1, then `dec hl` (reuse_stepped_pair) | 1 (combine_word_loads, then the value pass drops the repeat) |
| clang -Os | 2 | 2 |

Root cause is older: dcc_data.c:222 writes `;@dcc.volatile-global` only when the whole object is volatile, so
dccpeep cannot know. The parent already merges `g1=s.b; g2=s.b;`; the branch loses more. Remedy: emit the
marker for any global whose type contains a volatile member.

With B1 and B2 patched in scratch copies of both trees, 280 programs (seeds 1000-1279) showed no other
branch/parent access difference.

## Non-blocking, new in the branch

### N1. Some functions lose frame cleanup and get larger
Commit 74e309e1. `allocation_base_is_unused` now returns 0 at a label; the old loop stepped over it. So when a
label follows `ld sp,hl` before the next call or use of HL, `prepare_function` rejects the function for the frame
passes too, and dead slot stores and reloads stay.
Output lines without `;` lines:

| test | parent | branch | branch, label `break`s instead |
|---|---|---|---|
| tgmtime | 1107 | 1166 | 1102 |
| tbytcmp -g | 2111 | 2400 | 2111 |
| twloop -g | 1454 | 1708 | 1450 |
| tszswap -g | 589 | 796 | 589 |
| ta1reset | 9175 | 9354 | 9339 |

ta1reset (and a1) grow mostly for another reason, not found. Over 983 tests the branch is still smaller:
691645 -> 675235 instructions. 16 tests grow by 2 or more without -g. With -g many more do, but dccmake does not
run dccpeep on -g builds by default. I checked size only: the `break` variant was not tested for correctness.

### N2. Long runs of comment or blank lines
20000/40000/80000 lines: parent 0.21/0.65/2.66 s, branch 0.54/2.14/9.61 s. Both quadratic, branch about 3.6x
slower. `pass_combine_loads` calls `next_code_line` from every comment line. Skip non-code lines at the top of the
loop. Unlikely in real programs (`;@dcc-` records do not count).

### N3. Idempotence
Not a property of the parent either. Of 984 tests, plain mode: 253 change on a second run in both trees, 47 only
in the branch, 1 only in the parent. New ones are missed optimizations, mainly `jp` that now reaches as `jr`:
`pass_jp_to_jr` does not run after the combine loop and `pass_drop_arguments`.

## Non-blocking, in the parent too
- Peep merges volatile global reads: `g1=(uint8_t)v; g2=v&0x0f; if(v&4) g3=2;` reads v 3 times unoptimized, once
  in parent and branch (a/v4.c).
- dcc itself: `volatile int16_t l=n; l=3; return l&1;` never reads l; the statement `v;` reads nothing.
- `-gline`: register locations go stale once the register is reused. In a/d3.c, dcc-debug-host shows x=0 or 5
  where x is 4660, in parent and branch, and unoptimized code has stale ones as well. By comparison with
  unoptimized values, about 24% (parent) and 27% (branch) of 8594 sampled register locations differ.
- `dcc -gline tests/tcapblk.c` writes 536 MB; dccpeep needs >100 s in the parent, >800 s (stopped) in the branch.
  Not analysed further.

## Tested, no fault found
- 160 builds of 40 generated programs (goto, switch, loops, longs, struct arrays, 6-argument calls) against clang:
  nopeep, peep, peep -Os, peep with stack check: all SAME. dccmake passes `-closed-program` in these.
- Inline asm (a/asm1.c): runs of `pop bc`, `ld hl,(_x+1)`, octal/hex/char constants, `jr $+4`, adjacent byte
  constants: every line kept, same output as nopeep and parent.
- Hand fixture fx/f1.mac, the same shapes outside asm blocks, plus labels between joined lines and a symbol `_hl`:
  only the `_hl` low-byte load changed, correctly.
- Determinism and CRLF input: no difference over tests/.
- Debug records (-g, -gline, with and without -Os): same as parent except tbcshl -g, where a loop is no longer
  rotated and so two repeated line records are absent. 7 source lines with executed records in the parent had
  none in the branch over 50 generated programs; not investigated.
- dcc-debug-host: metadata accepted, breakpoints, frame and argument values the same as the parent before and after
  6-argument calls (a/d1.c).
- Host time: linear and close to the parent for many `add hl,sp`, `push hl`, `pop bc`, constants, `or a`, many
  functions. check-compile-scaling.py: no probe worse than the parent in a repeated way.

Not tested: frameless functions as a separate group, `-closed-program` against open builds beyond size, dgbee.

## Z80 ideas
- Run `pass_jp_to_jr` once more at the very end.
- `and 1 / ld l,a / ld h,0 / ld a,h / or l / ret z` -> `and 1 / ret z` when HL is dead.
- `ld h,0 / ld a,h / or l` -> `ld a,l / or a`.
- `ld hl,2 / ld a,l / ld (_g),a` -> `ld a,2 / ld (_g),a`.
- `ld hl,-1 / add hl,sp / ld sp,hl` -> `dec sp`.
- `ld hl,0 / jr z,L / inc hl / L: ld a,h / or l / jr z,M` (ta1reset) -> branch on the first flag.
- Drop the IX frame (`push ix / ld ix,0 / add ix,sp / pop ix`) in functions that never use IX.
- `ld e,(ix-68) / ld d,(ix-67)` straight after storing the same pair: goes away with N1.
