# Review brief: types2b, third version

You review four commits of the C compiler dcc (host: Linux; target: Z80 CP/M, int and pointers are 2 bytes, long and float are 4).
Try to break them. A clean verdict must be earned by programs that ran.

- Head: worktree `~/dcc-wt/tyr` (b0c267ae). Parent: `~/dcc-wt/tyo` (2bb515a0). Both are built. Do not edit, build, check out or run
  `runall.py` in either. Do not touch `~/GitHub/dcc` or any other worktree. No git writes, no pushes.
- Read: `git -C ~/dcc-wt/tyr diff 2bb515a0 HEAD -- src`, `~/dcc-plan/reports/types2b.md`, and `types2b-review.md` (two earlier reviews of the
  first commit, which blocked it; confirm that A, B and findings 1 to 4 are gone).
- The commits: (1) every expression knows the row it points to; (2) an expression knows how many pointer levels its declaration had, if more
  than two (`levels` in AstNode): steps, `&v[0][1]` and `sizeof` count pointers, and a use the type code cannot hold is an error; also
  `*s.z[i]` of a member `char **z[2]` (BUG-388); (3) no guess any more that a pointer set once to `&array` points to a row; `*&x` of a
  compound literal or a variable-length array is x; (4) a `?:` as the last argument of a call with register arguments (BUG-389).
- Tools you may copy to your own folder and change: `~/dcc-plan/repro-s6/types/landing2/` (`m.py` compiles and runs a program with clang and
  the trees you name; `c3.py`, `run.py`, `run2.py` third levels; `rp4.py`, `dl.py`, `r3.py`, `r4.py`, `f1.py`, `rv.py` rows; `fastq.py` BUG-389).
  Correct the paths in them. Work only in `/dev/shm/types2b-review3`.
- The machine also runs other checks. Use at most 6 processes, `nice -n 19`, and make each script end in about a minute. At most 300 random
  programs a run. Limit the output of every program you run (`ulimit -v 2000000`, `timeout 5`, `head -c`). Delete large files when done.

## What blocks

1. A valid program that is right on the parent and wrong, rejected or slower on the head. Before you report a rejection, check that the parent is
   right for every value: `!**v` of a `char ***v` reads one byte on the parent and is wrong for a pointer whose low byte is 0.
2. A program the parent rejects that the head compiles to a wrong value. This holds also when compiler-bugs.md already names the cause.
3. Compile time or memory that grows faster than linearly where the parent's does not.
4. A crash of the compiler, an uninitialised read, or state left over from one declaration or inlined call to the next.
5. An error message whose advice gives a wrong value when it is followed.

A program that is wrong on both trees does not block; list it with a one-line program.

Pay attention to: ordinary programs with `char **`, `int **` and struct pointers (a false error in one of them is the worst case); members,
arrays, parameters (also K&R and inlined), statics, block locals, function results, typedefs, casts and `sizeof` with three and four levels;
`void ***`, struct and `long` targets; pointers to arrays of three-level pointers; differences and comparisons; `?:`, comma, assignment and
compound assignment as operands; pointers to functions whose result has three levels; rows in the same places as in the earlier reviews;
pointers that take the address of an array in every spelling; the code of the test corpus, which must be the parent's except for new tests.

## Report

Write `~/dcc-plan/reports/types2b-review3.md`: first line `CLEAN`, `NON-BLOCKING` or `BLOCKING`; then each finding with a minimal program, the
results of clang, parent and head, and the cause as far as you followed it, saying what you did not trace; then what you tested, with counts, and
what you did not get to. Save it early and add to it, so that nothing is lost if you are cut off. No trailing spaces, no addresses of people.
Your last message: the verdict and one line per finding.
