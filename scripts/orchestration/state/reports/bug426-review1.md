BLOCKING

# Review of bind/b426 at 9befd8ec (parent 724b68b6)

One new fault blocks: dccpeep makes wrong code for short functions that end in a helper call behind a test. 120 of 1800
random programs are right on the parent and wrong on the branch with default options. Commit 1 is clean in everything I ran.
Files named below are in ~/dcc-plan/repro-s6/bug426/.

## B1 (blocking, new): reads at a conditional jump out of the function are not seen

b2.c, default options (dccpeep -Ot; -Os is wrong as well in the random runs):

    #include <stdio.h>
    #include <stdint.h>
    static int16_t nem(int16_t a, int16_t b) { if (a != b) return a * b; return 7; }
    static int16_t neq(int16_t a, int16_t b) { if (a == b) return a * b; return 7; }
    int main(void) { int16_t i; for (i = 3; i < 6; i++) printf("%d %d\n", nem(i, 4), neq(i, 4)); return 0; }

| build | line 1 | line 2 | line 3 |
| --- | --- | --- | --- |
| clang | 12 7 | 7 16 | 20 7 |
| parent, peep and nopeep | 12 7 | 7 16 | 20 7 |
| branch, nopeep | 12 7 | 7 16 | 20 7 |
| branch, peep | 12 7 | 7 0 | 20 7 |

Code of neq:

    parent: push hl / or a / sbc hl,de / pop hl / jp z, __mulu
    branch:           or a / sbc hl,de          / jp z, __mulu      (HL is a-b, not a)

Cause: pass_call_to_tail_jp and pass_branch_over_jump make `jp cc,__helper` inside the fixed-point loop.
build_function_flow (peep_dataflow.c) adds a successor only for a target found in the function, so such a jump has only its
fallthrough. solve_values_live then reports HL dead and pass_elim_dead_hl_save deletes the save. The same happens with
`__fastcall` callees (function g in p1.c: clang and parent 5, branch 1) and with unsigned `<` (`jp c, __mulu`).
The old regs_read_after answered "read" for an unknown label, so the five Boolean folds also lost that protection; I did not
find a program in which a fold itself goes wrong.

Trial fix (trial-fix.diff, scratch build only): mark a line whose jump target is not in the function, and treat everything as
live out of it in both register solvers and in solve_values_live. With it, all -Ot, -g, -gline and stack-check runs of the 1800
programs agree with clang. Output for the 999 corpus programs (plain, -Ot) differs from the branch in two only: na and wumpus.
A unit test with a helper tail behind `jp z` is worth adding.

## Old faults (the parent has them too; not blocking)

### O1: same flow gap, other passes (default options)

p1.c, function f: `static int16_t f(int16_t a) { if (a < 2) return fq1(a); return 10; }`, where fq1 is an assembly
`__fastcall` function that returns a * 2 + 1. Values of f(0), f(1), f(2), f(3):

| build | output |
| --- | --- |
| clang | 1 3 10 10 |
| parent, peep | 489 489 10 10 |
| branch, peep | 489 489 10 10 |
| parent and branch, nopeep | 1 3 10 10 |

The load of L is deleted before `jp c, _fq1`. 25 of the 1800 programs fail on the parent with default options. The trial fix
repairs all of them.

### O2: dccpeep -Os removes an IY save although an argument is read

osbug.c (random program, seed 7426557, not minimised). `REPO=<worktree> bash pred.sh osbug.c` exits 0 when -Os is wrong and
-Ot is right; it does so for parent and branch.

| build | output lines 49 and 50 |
| --- | --- |
| clang | f13 -36, f13 -36 |
| parent and branch, -Ot | f13 -36, f13 -36 |
| parent and branch, -Os | f13 0, f13 0 |

Cause, from reading the passes and the output: pass_larg_stubs turns `ld l,(ix+6)` / `ld h,(ix+7)` into `call __la2` before
pass_unused_iy_save runs. That pass declines on a visible positive ix offset, but does not know the stubs. It removes
`push iy`, the argument moves to ix+4, and __la2 still reads ix+6. The trial fix does not help; 10 of the 1800 programs
still fail under -Os with it. I examined only this one, so the other nine may have another cause.

## Compile time

- scripts/check-compile-scaling.py: parent and branch agree within noise on every row.
- scale.py (shaped .mac input, 250 to 2000 repeats): HL saves, saved_word_compare shapes and subtract Booleans are level with
  the parent. Byte-compare Booleans (`cp (hl)`, 0/1, `or l`) cost about twice as much: 2000 folds take 3.7 s on the parent and
  6.9 s on the branch in one function, 4.4 s and 8.1 s in 2000 functions. Both grow about 4x per doubling. Each fold bumps the
  version, so the next query rebuilds the flow and liveness. Non-blocking; collecting the folds first would remove it.
- tcapblk -gline: no finished time for either. dccpeep -Ot was stopped at 280 s on parent and branch, run side by side.
  Without -gline it takes 0.22 s (parent) and 0.26 s (branch). The problem is old.

## Coverage

- Read all three commits and the amended delta. Every writer of lines[] and nlines bumps the version; no stale-cache path found.
- Corpus: 999 programs, 4 modes (plain, -closed-program, -g, -gline), -Ot and -Os. Parent and commit 1 are byte-identical
  except tcapblk -gline, which timed out in all. That run used the earlier head d727b7e1 for the branch: 276 outputs differed
  from the parent; I read the plain -Ot ones and saw no fault. At 9befd8ec I repeated plain -Ot only: identical to d727b7e1.
  The corpus was compared as assembly, not run.
- Random: 1800 programs, new seeds (7426101 to 7461199), on three machines against clang with ASan and UBSan (shift check off).
  Modes: 1200 with peep, nopeep and -Os; 600 with peep, -gline, -g, stack check and -Os. nopeep (branch only): no difference.
  peep: branch wrong in 145, parent in 25. -Os: parent wrong in 38. No program was newly rejected.
- The generator covers Booleans, inline functions, switch, loops, int8 to int32, helper tails, fastcall with 1 to 3 arguments and
  inline asm beside C.
- By hand: struct and long returns, void and word functions side by side, varargs, setjmp, recursion, function pointers: same as
  clang on both, with peep, nopeep and -Os. .mac cases: local subroutine, frame slot made by push hl, A after a fold: same as
  parent.
- Unit tests test_dccpeep_live_bool and test_dccpeep_wide_frame: 13 pass.
- Not covered: the full regression suite, source debugging in dcc-debug-host, interrupts, and a local subroutine whose caller
  reads HL after a Boolean fold.

## Z80 ideas (not measured)

- `push de` ... `pop de` around `or a` / `sbc hl,de` is useless when the range does not write DE.
- Unsigned `<` with HL live: `ld a,l` / `sub e` / `ld a,h` / `sbc a,d` needs no saves.
- Equality with HL live: `or a` / `sbc hl,de` / `add hl,de` keeps Z and restores HL without the stack.
- -Os, HL dead: `or a` / `sbc hl,de` is 3 bytes (19 T) against 4 bytes (16 T) for the byte form.
- `ex de,hl` / `ld e,l` / `ld d,h` can be `ld l,e` / `ld h,d`; `ld hl,(x)` / `ex de,hl` can be `ld de,(x)` when HL is dead.
- tptrtst: `ld hl,1` / `ld c,l` can be `ld c,1` when HL is dead.
- `ld hl,0` / `jr nc` / `inc l` / `ld a,l` / `or a` / `jr z`: branch on carry when the Boolean is not read later.
