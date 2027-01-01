NON-BLOCKING ONLY

Review of z80-combine, d21839d4..d800f915 (src/dccpeep). Scope: registers, flags, values, stack.

The branch was rebased while this ran and its tip is now b5d76f72. That tip has a
commit ("Keep both bytes and every read of volatile globals when dccpeep joins
loads") that is not in d800f915. I did not review or test it.

# Findings

No wrong code, rejected program or crash added by the change was found. Host compile
time was not measured (the other reviewer has it).

## 1. Non-blocking, parent too: a `public` line is lost in hand-made input

When `call X / ret` is directly followed by `public _f`, without `;@dcc.lto end`
between them, one `public` line disappears. Input: `ctx.raw` (12 `public` lines; 11
remain after the parent and after the branch). The functions then merge and the return
markers of the neighbour apply, so returned registers can be treated as dead.
The pass responsible was not identified.
dcc writes `;@dcc.lto end` there; `tl.c` keeps all 14 `public` lines in both trees.
I saw no C program that triggers it.

## 2. Non-blocking, parent too: six hand-made functions change meaning

Each was shrunk (`s*par.txt`) and fails in the parent and in the branch.

- 5020, 5097, 5100, 5210, 5282: these call `__mulu` or `__mods`, which dccpeep replaces
  (`mulu_pow2`, `const_divmod_helper`). The result in HL is not what differs, as far as
  I can tell: the code goes on to use DE, A or flags that the helper leaves behind.
- 5169: `ld de,3 / add hl,de` -> three `inc hl` (`ld_de3_to_inc`, peep_pass_once.c).
  The carry of the add is read by `jp nc` after the loop's back edge:

      L2: jp nc,L3
          ld (_k),de
      L3: ld de,3
          add hl,de
          ...
          dec b
          jp nz,L2

I saw no dcc output that reads an add's carry in a later block, or that reads a
helper's scratch registers. This is a judgement from the output I looked at, not a proof.

# What was checked by reading

- `stepped` values: cleared on any write of a half register, at labels, directives and
  unknown effects (calls, exx, ex (sp),hl, djnz). Value numbers only grow, so a stale
  one cannot match. Steps are exact through the 16-bit wrap and when they return to 0.
- Edits of the numbering stage keep every register value. Matches of several lines plan
  all the lines they cover, and later matches skip planned lines.
- `pass_drop_arguments` asks for BC, HL and carry dead; `add hl,sp` keeps S, Z, PV.
  Conditional returns, rst, tail jumps and unknown calls count as reading everything.
- `stack_address_only_reads` refuses a store, push, exchange, arithmetic or control flow
  while the SP address is held. The pass that removes stores (`pass_frame_values`) still
  refuses functions that read through SP. setjmp and volatile accesses are refused.
- `allocation_base_is_unused` allows the new stores only in the prologue with HL untouched.
- `ldir` is modelled as writing Z, although the Z80 keeps it (parent too). No dcc output
  seen depends on it.

# What was tested

| Test | Programs | Result |
|---|---|---|
| C fuzz c4 | 300 | branch peep = branch nopeep = parent peep = clang, all 300 |
| C fuzz c2 | 300 | branch peep = nopeep = parent, all 300; 179 match clang |
| C fuzz c3 | 300 | branch peep = nopeep = parent, all 300; 202 match clang |
| Assembly fuzz with a Z80 simulator, 4 states each | 3600 functions | 0 faults only in the branch; 6 common (finding 2) |
| Parent output fed to the branch | same 3600 | 0 faults |
| Hand-written hw/h2.c, hw/h3.c | 2 | branch and parent, peep and nopeep: SAME as clang |

- c4 is c3 with one generator fault removed: writes such as `*lp++ = f(*lp)` are undefined
  in C. Without them none of the 98 clang differences of c3 is left. The c2 differences
  (121) were not examined; branch and parent print the same there.
- No program was slower. c4: 459,404,835 -> 456,630,318 cycles (-0.6%),
  6,026,752 -> 5,972,224 bytes (-0.9%).
- The C programs cover pointer loops, longs through pointers, globals changed between
  reads, 10-argument calls with used and ignored results, nested calls, structs by value,
  VLAs, varargs, setjmp, recursion, frames beyond -128, float, unsigned compares, a switch,
  and `__fastcall` routines that destroy BC and DE.
- About a tenth of the assembly runs stopped in the simulator (wild pointers) and prove nothing.
- An earlier assembly run of 12000 functions without `;@dcc.lto` lines gave 4 reports.
  1531 is finding 1 and 1576 shows the same symptom. 1620 and 1670 (branch run on parent
  output) were not explained. The run with the lines dcc writes had none.
- Not tested: running -Os output (other reviewer), host time, real hardware.

# Z80 ideas (not measured)

1. Drop arguments when HL holds a used result and DE and carry are dead:
   `ex de,hl / ld hl,2N / add hl,sp / ld sp,hl / ex de,hl` is 35 cycles, 7 bytes.
   Six `pop bc` are 60 cycles, 6 bytes; five are 50 cycles, 5 bytes.
2. 5+ `pop bc` where only the last BC is live are refused as a whole. Drop N-1 in one
   step and keep the last pop.
3. `push ix / pop hl / ld de,-10 / add hl,de` is computed again for each use of the same
   frame address. Keep it in a free pair, or fold a following constant add into the offset.
4. Loop counters and pointers stay in slots: `ld c,(ix-6) / ld b,(ix-5)` is loaded again at
   the loop bottom (`_vs`) although BC might carry it round the back edge.

Files: c4/, c4.log, hw/, s*par.txt, afuzz.py, sim.py, cgen2.py, cmp3.py.
