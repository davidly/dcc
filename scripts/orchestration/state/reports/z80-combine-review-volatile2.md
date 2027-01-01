BLOCKING

# Second review of z80-combine: b5d76f72 against its parent d193c4c3

The fixes for B1, B2, N1 and N2 hold for what they cover. One case of the same class remains (R1).
Reproducers: `v2/`. Harness: `gen3.py`, `volrun3.py`, `osgen2.py`, `osrun2.py`, `szn.py`.

## Blocking

### R1. Volatile reads of a plain global through a pointer to volatile are merged or narrowed
The fix goes by symbol name. Here the object is not volatile; only the access is.

    int16_t buf, a, b;                                                   (v2/w1.c)
    static inline int16_t rd(volatile int16_t *p) { return *p; }
    void twice(void) { a = rd(&buf); b = rd(&buf); }
    int16_t low(void) { return *(volatile int16_t *)&buf & 1; }

| | twice | low |
|---|---|---|
| parent | `ld hl,_buf / ld a,(hl) / inc hl / ld h,(hl)`, two times | reads both bytes |
| branch | `ld hl,(_buf) / ld (_a),hl / ld (_b),hl`: one read | `ld a,(_buf)`: one byte |
| clang -Os (arm64), same forms in v2/i.c and v2/r.c | two 16-bit loads | one 16-bit load |

ntvcm trace of `twice(); low();`, reads of buf+0 / buf+1: parent 3/3, branch 2/1.
Same result for (v2/r.c, v2/i.c):
- `volatile int16_t *p = &g; n1 = *p; n2 = *p;`
- `while (!(*(volatile int16_t *)&g & 0x80));` (low byte only; it is still read in every round)
- `n1 = R16(g) + 1; n2 = R16(g);` (second read becomes `dec hl`)
- `((volatile int16_t *)ar)[2]`, twice or with `& 1`
- `*(volatile int32_t *)&s.l` twice (one read), also through an inlined `rl(volatile int32_t *)`

Cause: dcc emits these as byte loads through HL, which the parent's value pass never treats as repeats.
`combine_word_loads` turns them into `ld rr,(X)`. The value pass, `reuse_stepped_pair` and
`combine_low_byte_load` then see an ordinary global.
On the standard: C17 ties volatile to the object's type, so a strict reading allows this. gcc and clang keep these
reads, C23 speaks of volatile lvalues, and the scope I was given counts pointers to volatile. If you decide
otherwise, the verdict is NON-BLOCKING ONLY.
Possible remedies, neither tried: dcc puts a `;@dcc.volatile` tag on the loads of a volatile access
(`is_plain_load` already refuses tagged lines), or names a global volatile when a volatile access is made through
its address.

## The fixes

**B2, markers.** v2/m.c has 50 globals and static locals that must be listed and 8 that must not. All are right:
arrays (also 2-D), nested, anonymous, unions, bit-fields, typedefs of struct, array and volatile types, `*volatile`
members, volatile function pointers and arrays of them, extern (also completed later), static locals, block-scope
structs that shadow a tag. Not listed, correctly: pointers to volatile, and arrays and members of such pointers.
I read every use of an absolute operand in the stages the branch adds or changes: `number_global_load`,
`reuse_stepped_pair` and `combine_low_byte_load` ask `peep_symbol_is_volatile`, which cuts `_s+4` to `_s`.
`combine_word_loads` and `combine_long_load` keep the count and order of byte reads.

**B1, access comparison.** 280 programs, seeds 6000-6279, no scratch patches; odd seeds add 9 new kinds of object
and static locals with volatile members. I ran four builds: unoptimized, parent, branch, and branch dcc with the
parent's dccpeep.
- branch dccpeep against parent dccpeep on the same dcc output: 0 of 280 differ.
- branch against parent: 12 differ, each with 6 more accesses in the branch. Those are reads the parent loses.
- output: all 280 equal to clang in all four builds.
The generator does not make R1's form; I found that by hand.
Volatile locals and parameters, and locals with volatile members (v2/l.c): no change from the parent.

**N1, stepping over labels: sound.**
- Only the fall-through path carries the new SP in HL. A jump to the label brings the HL of its own path. If that
  were still the base, it would have come through the fall-through first.
- In the prologue the scan ends at the first instruction that reads or writes HL or changes control flow. So at a
  call, no HL write lies between it and the allocation.
- Otherwise `peep_registers_dead_after` decides, and it follows all paths.
- `;@dcc.fastcall` call directly after the label: the scan does return 1, although the callee may read HL. That
  would matter only if the new SP itself were the argument. dcc always emits a write of HL for an HL argument, which
  ends the scan, and a local whose address is taken is in `;@dcc.frame-objects`, so its stores stay. I found no
  pass that drops the HL write because HL already holds the base.
- A hand fixture with such a call (v2/h.mac) gives the same output in parent and branch. Programs with real
  fastcall functions taking `&local` in loops and at labels (v2/fc3.c) match clang, with and without dccpeep.
  None of them had the call directly after the allocation, so for dcc's own output this rests on the reasoning.
- Size over 983 tests: 691445 -> 674426 instructions; no test grows.

**N2, comment skip.** A skipped line can never start a match, so nothing is lost. 20000/40000/80000 comment lines:
parent 0.22/0.82/3.42 s, branch 0.23/0.84/3.31 s. Blank and label runs are also level with the parent.

**find_structs_with_volatile_members.** No crash and no measurable time (at most 0.008 s for all of dcc): 250 levels
of nesting with tags declared in either order, 40 inline levels, 255 structs, 2048 members, self-referencing and
mutually referencing structs, a struct never completed. The limits (255 structs, 2048 members) bound it at 256
rounds of 2048 steps. 256 structs give the usual "too many structs".

## Also run
160 builds of 40 new generated programs (goto, switch, longs, struct arrays, 6-argument calls) against clang:
unoptimized, peep, `-Os`, stack check: all SAME.

Not repeated from the first review: debug records, CRLF, determinism, inline asm. This commit does not touch them.
