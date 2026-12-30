CLEAN

Review of e643c785 (types-step, the BUG-383 fix alone) against its parent b9514fcd and clang (-std=gnu99 -fsigned-char). No finding: no
wrong value on the head, no regression, and nothing that blocks. Both builds carry the version of their commit.

## 1. The argument-step programs

- 128 programs of the last review, with and without the peephole pass: 102 right on both, 26 wrong on the parent and right on the head.
  None is rejected, and none is worse than on the parent.
- 91 new programs aimed at the check (section 2), with and without peephole: none wrong or rejected on the head.
- 32 files of tests/ that contain `*p++`, `*p--` or `p++->`, plain and with -g: the generated code is identical.

## 2. The check itself

- `root` is always set where it is used: mir_stable_pointer_argument_address() writes it on its only successful return.
- `root` comes before `argument` in the instruction order. Its value feeds the indirect load, whose value feeds the MIR_ARG directly. A
  value that crosses a branch goes through a MIR_PHI, a store or a conversion, so its use is no MIR_ARG and the function returns 0.
- Both point into mir.insns: mir_definition() returns an element of that array. The comparison of the two pointers is valid.
- Other opcodes that can change the pointer (MIR_CALL, MIR_STORE_INDIRECT, MIR_COPY_AGGREGATE) are not in the scan. I found no valid
  program in which that gives a wrong value. The loaded value must go straight from the load to one MIR_ARG, so the change has to lie in
  the same call:
  - In the same argument, only the step of the pointer itself can come after the load. For a named pointer that is a MIR_STORE.
    `*(*pp)++`, `*s->p++` and `*t[k]++`
    either have no MIR_LOAD of a global as root or are stored the same way; they are right.
  - In another argument, C leaves the order open. `f(*p, g())` may read `*p` after `g()` has changed p. The read is then late as a whole
    (pointer and element), so it is one of the two allowed results.
  - A value that a program keeps over a sequence point (`t = *p; g(); f(t);`, also `register`, `const`, or a local of an inlined function)
    goes through a MIR_STORE and a MIR_LOAD of its own, so this function does not see it.
  This is an argument from the code and from tests, not a proof. Should a later pass forward stored locals to arguments, calls and
  indirect stores would have to be added to the scan.
- Tried for this: changes by a call, through `&p`, by memcpy and struct assignment, in a branch, loop and switch, before and in inlined
  functions, by a block `extern`, for static locals and members, volatile pointers, several arguments and nested calls.

## 3. Compile time

The scan covers a part of the instructions that the loop above has just read in full, and stops at the first match. It adds a comparison
of locations for each MIR_STORE in that part, and the name lookup in it is hashed. So it adds no higher growth. Measured in seconds
(parent/head, best of 3, other work on the machine):

    shape                                        n=50           n=100          n=200
    g2(*v, g2(*v, ...)) nested                   0.023/0.025    0.059/0.034    0.132/0.165
    g2(*v++, g2(*v++, ...)) nested               0.028/0.046    0.048/0.082    0.252/0.332
    g2(*v, (x=1) + g2(...)) nested               0.038/0.041    0.165/0.160    0.557/0.660
    s += g(*v++); n times                        0.035/0.042    0.093/0.087    0.061/0.049
    g2(*v, (l0=1) + (l1=1) + ...) n locals       0.033/0.024    0.080/0.067    0.184/0.218

The second shape costs a little more because its loads now need real code. At n = 400 the nested shapes are rejected by both; the last two
take 0.143/0.152 and 0.410/0.393.

## 4. BUG-384 and BUG-385

Both programs show faults of the parent, and the head gives the same: bug384.c prints 254 (clang 6), bug385.c prints nothing readable
(clang c). The baselines hold the values of clang. The texts are right: a row of integers and a prototype (BUG-384), and the function
without `inline` (BUG-385), are right on both. One detail for BUG-385: the first element, `(*p)[0][0]`, is wrong as well.

## Not checked

The test suite, prepush and the diagnostics runs, dccpeep, the other files of tests/, and sanitizers on dcc.
