CLEAN

Second review, final head 2e58fbb2 against the parent 02e67cca. The compiler source of this head is that of fcc39ab7
(29b9ff6b, f8018d9d, fcc39ab7). The two commits after it add known-bug reproducers and widen a fuzz tally.
No program was found that is right on the parent and wrong, rejected, larger or slower on the head.

## Tested on the final head

Generated code, branch against parent (genh.py, names hidden in nested blocks):
- Seeds 9301 and 9302: 300 programs, all byte-identical.
- The same 300 with the body of `main` in a macro (half) or an include file (half), used five times in nested blocks, so that
  several declarations come from one text (macr.py): all byte-identical.
- With -c: 300 programs, all identical. With -gline: 150, all identical.
- With -g: 300 programs, 24 differ. All 24 are in the macro and include set of seed 9302, and only in the struct number inside
  the type field of `;@dcc-var` lines. The body is parsed less often, so fewer struct numbers are used up. After renumbering
  the structs in order of appearance, all 150 programs of that set agree (strs.py).

Values against clang:
- Macro and include set of seed 9301: 94 of 150 right on both; 2 differ from clang in the same way on both; 54 not usable
  (clang rejects them, or the host run fails).
- 100 programs of seed 9302 and 19 written by hand for hidden names, labels, `goto`, narrow results, macros and block functions,
  with and without peephole: no difference between branch and parent. 3 of the 119 differ from clang on both.
- The programs that differ from clang on both sides were not all analysed. One compares an int16_t with a uint16_t, which
  depends on the size of `int` (a generator fault), and one hand program depends on the host's struct alignment.
- The 42 file-scope programs of the parked item: branch and parent agree on all.

Before the final head, on 21c67590, whose three first commits are the same: 400 programs of seeds 9201 and 9202, all
byte-identical. The first review (s6h-review.md) has 1600 more, the kernel variants of tsretmem and the compile-time shapes.

Not tested: the suite, diagnostics, prepush and the known-bugs run; sanitizers on dcc; stack-check code, bank and ROM options;
check-compile-scaling.py. kview-gen.py was read in the first review, not run.

## Parked: file-scope declarators (branch s6-declarators-parked)

Tested on dc033d26/21c67590 and on a scratch copy with the announced addition (clear the array facts after a direct function
pointer when the base type has none). All programs below are right on the parent, and fail in both versions of the fix.
Each needs `<stdint.h>`, `<stdio.h>` and:

    typedef int16_t row[3]; typedef row *Rp; typedef int16_t Fn(int16_t);
    int16_t buf[12] = {0,1,2,3,4,5,6,7};
    int16_t inc(int16_t x) { return x + 1; }
    Rp f0(int16_t k) { return (row *)buf; }

### 1. A base type that is a typedef of a pointer to an array

On the parent the parameters of an earlier declarator clear the array facts, so a later object is right by accident. Restoring
the facts spreads BUG-370 to it.

    Rp f(int16_t k), b = (row *)buf;
    int main(void) { printf("%d\n", b == (Rp)buf); return 0; }
    clang 1    parent 1    branch error DCC-E0906: array initializer list expected

    Rp f(int16_t k), b;                      /* `b = f(1);` is rejected too */
    Rp (*g)(int16_t) = f0, b = (row *)buf;   /* DCC-E0906 */
    Rp f(int16_t k), t[2] = { (row *)buf, (row *)buf };
        /* t[1] == (Rp)buf, sizeof t / sizeof t[0]: clang and parent 1 2, branch a wrong value */

Fixing BUG-370 first (an object of such a typedef is a pointer) removes this class.

### 2. Implicit int after a list

The restored facts are still set when the declaration ends, and a declaration without a type name does not parse a base type
that would clear them. (`-std=gnu89` for clang.)

    row *f(int16_t k), *b;
    n = 5;
    int main(void) { printf("%d\n", n); return 0; }
    clang 5    parent 5    branch error DCC-E0906: array initializer list expected near '5'

    row *f(int16_t k), *b;
    n;
    int main(void) { puts(n ? "set" : "zero"); return 0; }
    clang zero    parent zero    branch set

Also `row *a = (row *)(int16_t *)buf, *b; n = 5;`, `extern row *f(int16_t k), *b; n = 5, m = 6;` and `Rp f(int16_t k), b; n = 5;`.
The parent has the same fault when nothing cleared the facts: `row *a = (row *)buf, *b; n = 5;` or `row x; f(row *r), m = 5;`.
Idea, not tested: clear the typedef facts in the implicit-int branch of parse_translation_unit().

### 3. `Fn **` that the parent accepted

    extern Fn **unused;
    int main(void) { printf("%d\n", inc(5)); return 0; }
    clang 6    parent 6    branch error: unsupported use of a pointer to a function typedef in a declarator

    Fn *m, **n;
    int main(void) { Fn *q = inc, **r = &q; n = r; printf("%d\n", n[0](5)); return 0; }
    clang 6    parent 6    branch the same error

An unused `Fn **n;` (also `static`, `Fn ***n;`, `Fn *(*n);`, `Fn *(*n)(int16_t);`, `Vn **n;` for a void function) compiled
on the parent, and `sizeof n` was right. An error at the call through `*`, not at the declaration, would keep these.

### What was clean there

With the announced addition, 140 lists of 3 to 7 declarators (split2p.py, seed 502: initializers with casts, sizeof and compound
literals, functions, function pointers, K&R and implicit int definitions after the list) gave the same code or the same errors
as the same declarators one by one. The parent forms `Fn *o;` and `extern Fn *o, *p;` stayed accepted.

Programs: /home/dave/dcc-wt/scratch-rv-s6h, folders i1 (implicit int) and i2 (classes 1 and 3), gen3.py (forms of `Fn *` by use,
1360 programs), split2.py and tri89.py.
