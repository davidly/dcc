# z80-combine: shorter load, step and test sequences at the end of dccpeep

Branch `z80-combine`, code commit 25e1f9e7, parent 7a5ce45a.

| Commit | What |
| --- | --- |
| Join adjacent loads | byte constants into a pair, words and bytes from static addresses directly, `xor a` for `ld a,0` where no flag is read |
| Read a long at HL without the stack | 54 cycles, was 96, at about 1,190 places |
| Keep slot values across stack reads | a value known to be in a slot is not loaded again |
| Step a pointer back | `dec hl` instead of a new load of the pointer |
| Steps for small constants, repeated flag tests | `inc`/`dec` for an addend of up to 3, second test of the same flags dropped |
| Drop five or more argument words in one step | `ld hl,N / add hl,sp / ld sp,hl` where that is shorter than the pops |
| Volatile (several commits) | dcc names every global that is read or written through a pointer to volatile in `;@dcc.volatile-global`, and dccpeep neither joins nor drops those accesses (BUG-407). dcc marks a pointer assignment whose value is used in the field `stored_value_used`, cleared before the recorded kernel views are compared |
| Keep an unused read of a volatile word | BUG-420, older than the branch |

## Before and after, sum over the suite (975 rows)

| | parent | branch |
| --- | --- | --- |
| Optimized cycles | - | 24,466,987 fewer |
| Optimized size | - | 13,440 bytes smaller (in steps of 128) |
| Rows raised | - | 0 |
| Bugs 407, 420 | open | fixed |

## Checks

All on 25e1f9e7, parent 7a5ce45a.
- `prove.py --type fix`: 9 of 9 steps, 975 tests, no row raised, dead-code count 2 (the limit). Fuzz without a new failure.
- Sanitizers: 6264 compiles, no finding. Coverage as before: 97.7% (4162 of 4261), 511 events.
- The output of dcc itself differs for four programs. `tinlcap4`, `tnestfp` and `tvolopt` gain `;@dcc.volatile-global` lines. `tvlastep` loses `;@dcc.volatile-parameter`, rightly: in `volatile char p[][n]` the elements are volatile and the pointer is not. All reads of such elements are still made, before and after dccpeep, also with `-g`.

dccpeep itself takes about 12% longer on the scaling probe `tptrrhs` (about 40 ms on 15,800 lines). The ratio per doubling is that of the parent: a constant factor, no quadratic pass.

## Reviews

- Registers and flags (`z80-combine-review-registers.md`), volatile (`z80-combine-review-volatile.md`, `-volatile2` to `-volatile4`): the faults found are fixed.
- `z80-combine-review5.md` on the final code before the last rebase: non-blocking. N1 is fixed as BUG-420. N2, a needless volatile marker in `tinlcap4.c`, has no effect on the code.
- `z80-combine-review6.md` on 25e1f9e7, the final code: non-blocking. About 11,000 runs of random programs against clang and volatile traces of 543 programs; nothing that the branch does worse than its parent. Two old faults are recorded: BUG-426 (wrong value) and BUG-427 (volatile reads joined). A third, wrong code with `DCC_MIR_NO_EXACT=1 DCC_MIR_PREFER_REGIONAL=1`, needs a diagnostic setting; it is not reduced and has no number.

## Z80 ideas left

Calls and rows of parameters
- `p[1]` of `p[][n]` calls `__mulu` with 1: load n. `add hl,hl` for `p[2]` and `p[4]`. `for (i..) *p[i]` calls `__mulu` in each pass: step a row pointer. `q != p[2]` is computed in each pass.
- After `p++` the parameter is copied to the frame. An inlined function in a static one reserves 4 bytes that nothing uses.
- Drop 5 or more argument words while HL holds a result: `ex de,hl` around the stack adjustment (35 cycles for 60). If only the last popped BC is live, drop the others in one step.

Read, change, write
- `++*(c ? &ca : &cb)` on char: `inc (hl)`. `(*(c ? &a : &b))++` with the old value used: 9 bytes and 56 cycles for 13 and 96. The `long` form: a chain of `inc (hl) / jr nz`, no frame.
- `long + 1`: `inc hl / ld a,h / or l / jr nz / inc de`. A constant long arm of `?:` is stored twice without dccpeep.
- `(unsigned char)x == 7` is a 16-bit subtraction. A byte counter goes through a second slot.

Found in the last session (cycles and bytes saved)
- Load `p` after `call __mulu` instead of `push`/`pop` around it: 21, 2. Hoist `i * n`, or step a row pointer.
- `push hl / ld l,(ix+4) / ld h,(ix+5) / add hl,hl / ex de,hl / pop hl / add hl,de`: `ld e,(ix+4) / ld d,(ix+5) / add hl,de / add hl,de`, 25, 3.
- `push hl / ld e,(ix+4) / ld d,(ix+5) / pop hl`: without the push and pop, 21, 2. `push hl / pop hl` side by side: 21, 2.
- A reload after HL was stored to its slot: 38, 6. A byte copy stored and loaded again: 38, 6.
- `ld de,2 / add hl,de`: `inc hl / inc hl`, 9, 2. `push ix / pop hl / ld de,4 / add hl,de`: `ld hl,N / add hl,sp`. Four unused `dec sp`.
- `dec hl / ld de,6 / add hl,de`: `ld de,5 / add hl,de`. More forms at the end of `z80-combine-review6.md`.
- `p[2]` read several times: `push hl / inc hl / inc hl / ld a,(hl) / pop hl` for each read; keep the address in HL.

Frames
- 32-byte `#itmp` frames in inlined accessors that nothing uses; an IX frame that nothing uses; dead stack clean-up before `ld sp,ix`.
- Frame analysis gives up on functions that save SP for a VLA (about 110), allocate with `or a / sbc hl,de / ld sp,hl`, or copy blocks through `ex de,hl / ldir`.
- Zero fills of 9 or more frame bytes (about 35). About 500 pointer slots hold a constant frame address; the cutoff `frame_bytes > 140` works against dropping them (`repro-bug396/f9075.c`).
- VLA functions: a byte move through a slot (68 cycles and 10 bytes per pass); old SP and size saved and never read (97 cycles, 16 bytes); `v + n` computed again in each pass; `++*(c ? &a : &b)` forms one frame address twice.

Addresses
- `ld hl,_h+4 / ld a,(hl)`: `ld a,(_h+4)`. `ld de,6 / add hl,de / inc hl / inc hl`: `ld de,8 / add hl,de`. What HL holds after `ld sp,hl` is computed again. `ld de,_k` before `ld (_k),hl` with DE unused. `push hl .. pop de` of a slot that can be loaded later. Dead `ld h,(hl)` (may be volatile).

Tests and constants
- `and 1 / ld l,a / ld h,0 / ld a,h / or l / ret z`: `and 1 / ret z`. `ld h,0 / ld a,h / or l`: `ld a,l / or a`. `ld hl,2 / ld a,l / ld (_g),a`: `ld a,2`. `ld hl,-1 / add hl,sp / ld sp,hl`: `dec sp`. `push hl / ld hl,N / ex de,hl / pop hl`: `ld de,N` in `-g` code.
- A `jr` that is taken costs 12 cycles, a `jp` 10: turning `jp` into `jr` late makes loops slower.

## Seen, not fixed

- A `call X / ret` loses its `public` line when the next function has no `;@dcc.lto end` before it. The register locations of `-gline` can be stale after the last pass. dcc itself drops a read of a `volatile` local whose value is not used.
