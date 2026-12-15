# T2a matrix: result differences are all parent miscompiles (BUG-212); 0 where the fix is wrong

Harness: `probe/T2a/matrix.py` (generator from the reviewer's gen3 matrix, chunks of 90 functions, one hash per function over 7 inputs x counts 0..14, Python model of C semantics with 16-bit int, built with dccmake peep and nopeep, run under ntvcm), `probe/T2a/analyze.py`, output `probe/T2a/matrix.out`.

| | result |
|---|---|
| functions | 6480 (6 left types x 1080) in 72 programs, peep and nopeep |
| FIXED (t2a ec9edb07) vs model | 0 mismatches |
| PARENT (t2a-base) vs model | 450 wrong functions (identical in peep and nopeep) |
| parent != fixed | 64 program/mode results, every one a parent mismatch |
| .MAC differing functions (plain) | 3888 of 6636 |
| COM size | peep: 72 programs, 0 grew, 72 smaller (2874368 -> 2718336 B summed over 128-B-rounded COMs); nopeep: 0 grew, 72 smaller (3231744 -> 3070080) |

Parent miscompile (captured as `gaps/T2ax1.c`, verified: clang vs t2a-base DIFF peep+nopeep, vs t2a SAME peep+nopeep): the VALUE of `lv <<= (y, y)` / `lv >>= (y, y)` (result used) where `lv` is a 16-bit memory lvalue (`short`/`unsigned short`/`int`/`unsigned` through array element, pointer deref, struct member, global struct member) and `y` is a nested-block `long`/`unsigned long` is the untruncated 32-bit shifted value on the parent (`a5a50` instead of `5a50`; `536868020` instead of `-2892`). Count shapes affected: `(y,y)`, `(a,y)`, `(z,y)`, `(0,*py)`, `(1,y[1])`, `(y=3,y)`, `(y++,y)`, `(y,y,y)`, `(y+z,y)`. The stored lvalue is right; only the assignment-expression value is wrong. Byte left types, plain locals/globals/statics/registers and unused results are correct on both.

So the T2a change is not byte-neutral on this class: it fixes BUG-212 (a main miscompile of the used value) and, on the same shapes, keeps the shift a word shift so code and COM are smaller (72 of 72 programs, none grew). The earlier statement "latent on main, neutral" was only true for non-comma shapes. The corpus has 0 triggers (instrumented scan of 1244 tests), hence RG/perf cannot see it. Regression test: `tests/tshlcnt.c` (fails on the parent, passes on the fix, peep and nopeep); width pin: MIR host test.

Summary: `matrix-result-diffs=0-after-fix` (fixed == model for all 6480 functions, peep and nopeep), `model-mismatches=0` (fixed), `parent-wrong=450` functions.
