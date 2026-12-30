# Review brief: BUG-386 and BUG-387

You review one commit of the C compiler dcc (host: Linux; target: Z80 CP/M, int and pointers are 2 bytes, long and float are 4). Try to break it.

- Head: worktree `~/dcc-wt/tyo`, commit "Fix *& of an array and a lost string address in dccpeep". Parent: `~/dcc-wt/typ` (4a3fb49f). Both are built.
  Do not edit, build, check out or run `runall.py` in either. Do not touch `~/GitHub/dcc` or any other worktree. No git writes, no pushes.
- Read `git -C ~/dcc-wt/tyo diff 4a3fb49f HEAD -- src` and `~/dcc-plan/reports/types-old.md`.
- Tools to copy and change: `~/dcc-plan/repro-s6/types/landing2/` (`m.py` compiles and runs a program with clang and both trees, PEEP=no without
  dccpeep; `ab.py`, `po.py`, `pt.py`). Work only in `/dev/shm/typesold-review`.
- The machine also runs a proof: at most 6 processes, `nice -n 19`, each script about a minute. Limit the output of every program you run.

BLOCKING: the change adds wrong code, rejects a valid program, makes a program slower or larger, or makes compile time grow faster than before; or a
program that the parent rejects now compiles to a wrong value, also when the cause is recorded in compiler-bugs.md. A fault that the parent has too
does not block: report it with a minimal program.

Pay attention to: the liveness snapshot `peep_bc_live_after()` (stale line numbers after an edit, several edits in one run of the pass, loops, inline
asm, `#asm` functions, functions at the end of the file, jumps between functions, calls of the runtime that read BC, `__fastcall` functions, -Os and
-Ot, -closed-program); `peep_value_effects()`, which other passes use through `peep_values_dead_after()`: check the claims about `__scf` and `__pchr`
against DCCRTL.MAC and for a user function of the same name; the mark 1024 in `mir_lower_row()`: `*&` of arrays of one to three dimensions, of members,
of compound literals, strings, VLAs, through casts, comma and `?:`, and pointers to whole arrays, which must still work.

Write `~/dcc-plan/reports/typesold-review.md`: first line `CLEAN`, `NON-BLOCKING` or `BLOCKING`; each finding with a minimal program, the results of clang,
parent and head, and the cause as far as traced; then what you tested with counts, and what you did not check. No trailing spaces.
