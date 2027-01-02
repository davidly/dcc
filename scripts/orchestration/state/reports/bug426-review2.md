NON-BLOCKING ONLY

# BUG-426, second review

Branch bind/b426 at 7c880a43, parent 724b68b6. Time used: about 20 of 40 minutes.
No program was right on the parent and wrong on the branch, and none was newly rejected.

## What was tested

| Test | Count | Result on the branch |
| --- | --- | --- |
| Random programs, general generator (gen.py, seeds 7510001-7511800) | 1800 | see below |
| Random programs, tail calls (gen2.py, seeds 8200001-8201200) | 1200 | see below |
| The same generators on the local machine (seeds 7520001-7520100, 8100001-8100060, 8300001-8300100, 8400001-8400300), some with stack check | 560 | no new fault |
| Label scan, corpus (tests/*.c), nopeep, default peep and -Os | 1000 files each | 0 jumps to an L label of another function |
| Label scan, random programs, nopeep, -Os and stack check | 200 programs | 0 |
| Arrow kernel driven directly against clang | 61 calls | 130 of 130 lines equal, peep and nopeep |

gen2.py makes int8, uint8, int16, uint16, int32 and void functions with up to 4 arguments, fastcall and ordinary callees,
calls in tail position behind tests, nested ifs up to 4 deep and loops with such calls.
The 3000 programs ran as default peep, nopeep, -Os, -g and -gline on the branch, and the same without nopeep on the parent:

| Result | Programs |
| --- | --- |
| Equal to clang in every mode of both trees | 2940 |
| Wrong with default dccpeep on the parent, right on the branch (BUG-426 or BUG-429) | 32 |
| Wrong with -Os on the parent only | 4 |
| Wrong with -Os on both, right with default peep on both | 13 |
| Differs in every mode, nopeep too: 16-bit against 32-bit int in my generators, all differences are multiples of 65536 | 11 |

One of the 32 is also wrong with -Os on both trees. These 14 -Os faults are all BUG-430: a dccpeep with
pass_unused_iy_save switched off gives the output of clang for each.

## Item 1: `leaves` (BUG-429)

It cannot go stale: rebuild_flow clears it with the other fields whenever program_version has changed.

p1.c (in ~/dcc-plan/repro-s6/bug426), default peep:

```c
static int16_t f(int16_t a) { if (a < 2) return fq1(a); return 10; }   /* fq1: __fastcall, 2a+1 */
static int16_t g(int16_t a) { if (a == 2) return fq1(a); return 11; }
for (i = 0; i < 4; i++) printf("%d %d\n", f(i), g(i));
```

| Build | First two lines |
| --- | --- |
| clang | 1 11, 3 11 |
| parent | 489 11, 489 11 |
| branch | 1 11, 3 11 |

I read the uses of successor_count. These do not look at `leaves`:

- **scalar_flags_dead_after (dccpeep.c, about 8358), non-blocking.** For `jp cc,outside` it follows the next line only, so it
  takes the flags as dead at the target. I have no wrong program. A scan of DCCRTL.MAC for public routines that use a flag
  before setting one found mostly `push af` saves, and no compiler helper that takes a flag as an argument.
  `if(flow->leaves){safe=0;break;}`, and the same for `origin`, would make it agree with the solver.
- The walks over ix stores (about 2055) and over the stack depth (about 2385), and loop_may_stop_early: harmless, because a
  jump out needs the frame gone first, or because the result is only a cost estimate.
- remove_dead_state and remove_unused_iy_save in peep_pass_frame.c: harmless for the same reason.
- peep_pass_values.c handles a jump with one successor by itself (it reads everything and is no VALUE_LINE_BRANCH).
  peep_pass_final.c needs two successors.

## Item 2: arrow kernel (BUG-428)

Every jump agrees with ashot. Apart from the version line, wumpus is the only corpus program whose dcc output changed:

| Place | parent | branch |
| --- | --- | --- |
| load of len | `ld e,(ix+219)` / `ld d,(ix+10)` | `ld e,(ix+10)` / `ld d,(ix+11)` |
| end of the loop | `jp nc,L11` | `jp nc,L219` |

So the parent also read the wrong length, not only the wrong label. The driver wdrv.c replaces main of wumpus.c with 61 calls
of ashot (38 missed, 7 hit the wumpus, 16 hit the player, 8 ran out of arrows). The parent printed none of the 130 lines.
The scanner lab.py flags exactly one function in the parent corpus, this one. A second scan of the branch corpus found no
word load whose two displacements do not follow each other.

## Item 3: tests

- On the branch: test_kernel_labels, test_dccpeep_live_bool and test_dccpeep_wide_frame pass (15 tests).
- With the parent tools: test_kernel_labels fails (L11 in ashot). In test_dccpeep_live_bool the tests for reads at the target
  (5 of 5 folds), deleted saves and jumps out fail. test_unread_boolean_is_folded passes, as it should.
- **tjmpout.c passes on the parent, peep and nopeep.** It guards against the fault of 9befd8ec only. `below` calls through a
  pointer, so it is no test of BUG-429. A `__fastcall` callee as in p1.c fails on the parent.
- Portability: I found no undefined behaviour and no path problem by reading. I did not run MSVC, GCC 11 or Windows.
  test_dccpeep_live_bool looks for `dccpeep` without .exe, so Windows skips it.
- The unittest step in ci.yml names its modules, and neither new file is among them. prepush.py finds both.
- test_kernel_labels checks wumpus only. The same scan over all of tests/*.c would cover every kernel the corpus reaches.

## Compile time

dccpeep seconds for 250, 500, 1000 and 2000 repeats, on a machine with other load:

| Shape | parent | branch |
| --- | --- | --- |
| byte-compare Booleans, one function | 0.12 0.27 0.97 3.72 | 0.12 0.42 1.57 5.78 |
| byte-compare Booleans, many functions | 0.12 0.38 1.29 4.40 | 0.23 0.69 2.10 8.26 |
| save, `jp z,__mulu`, Boolean, `jp nz,_g` in one function | 0.12 0.42 1.49 4.94 | 0.17 0.58 1.92 7.35 |

Same power as the parent, factor 1.5 to 1.9 at 2000. Subtract Booleans, saves and saved compares are about level with the
parent (at most 0.07 s apart at 2000).

## Code size

Of 1000 corpus files 40 have fewer instructions with the dccpeep of the branch and 3 have one more:

- tcnstjmp: the test of BUG-426; the branch keeps constants that the parent lost.
- na: `ld h,a` before `or l` / `jp z,_Z0056`. The target takes no argument, which dccpeep does not know. 4 cycles, 1 byte.
- tptrtst: `ld hl,1` / `ld c,l` instead of `ld c,1`, though HL is dead. 59315 cycles against 59301. Cause not found.

## Ideas for Z80 code

Counts are static, over the 1000 corpus files with default peep.

1. Two word arguments without a frame are loaded with two `ld hl,n` / `add hl,sp` walks and a save: 107 cycles, 17 bytes.
   `pop bc` / `pop hl` / `pop de` / `push de` / `push hl` / `push bc` takes 63 cycles and 6 bytes when BC is free and they are
   the first two arguments. An interrupt in between is safe, since the pushes write the words again. The second walk occurs
   107 times.
2. `push hl` / `or a` / `sbc hl,de` / `pop hl` before a z or nz jump (175 times): `or a` / `sbc hl,de` / `add hl,de` keeps Z.
   30 cycles instead of 40, 4 bytes instead of 5. Only when no other flag is read later.
3. `jr z,L3` / `jp __mulu` / `L3:` is left, probably because the tail jump appears after pass_branch_over_jump (28 times).
   `jp nz,__mulu` saves 2 bytes, 7 cycles on the way to the call and 2 on the other. `unequal` in tjmpout.c shows it.
4. A call through a volatile pointer stores the pointer in the frame and loads it again around the push of the argument.
   Pushing the argument through DE saves 76 cycles and 12 bytes, and the frame slot. `below` in tjmpout.c shows it.
5. Arrow kernel: `or a` after `xor 128` is not needed, since `xor` clears carry. 4 cycles, 1 byte.

## Not covered

Windows, MSVC and GCC 11 builds; debugger sessions on the -g output (only the program output was compared); the full regression
suite, which runs elsewhere. tcapblk with -gline was not timed again.
