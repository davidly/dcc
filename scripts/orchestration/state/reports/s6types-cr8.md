BLOCKING

Reviewed: branch s6-types at 46e0dee2 (and 2152debb, the commit below it) against
7b7d199e. The verdict is for 46e0dee2. All findings were run on 46e0dee2, with peep on
and off. Scratch is in ~/dcc-wt/cr8-scratch.

One finding blocks (1). It belongs to item 3 (BUG-351): the parent is right there only
because the size it always gives, that of a pointer, is the right one by luck.
Items 1 and 2 (BUG-347, BUG-350) and 46e0dee2 are clean.

## Finding against the change

### 1. BLOCKING, item 3: sizeof through an array of pointers is now too small in some forms

(a) Array of three-level pointers (q/d.c, q/i.c):

    #include <stdio.h>
    char ***w[2];
    int main(void)
    {
        printf("%d\n", (int)(sizeof w[1][0][0] / sizeof(char *)));
        return 0;
    }

clang `1`, parent `1`, branch `0`: the size is 1 where it should be 2. Likewise
`long ***l[2]`: `sizeof l[1][0][0]` is 4, and `struct S ***s[2]` gives the size of S (7).
The same through a typedef (`typedef char **CPP; CPP *tu[2];`, `sizeof tu[1][0][0]`).

(b) Array of pointers to an array whose row has the size of a pointer (q/e.c):

    #include <stdio.h>
    char (*q[2])[2];
    int main(void)
    {
        printf("%d\n", (int)sizeof q[1][0]);
        return 0;
    }

clang `2`, parent `2`, branch `1`. The same for a local `q`, for a typedef
(`typedef char R[2]; R *pr[2];`), and for `sizeof z[1][0][0]` of `char (*z[2])[3][2]`.
Also `sizeof pp[1][0][0]` of `long *(*pp[2])[1]`: right is 2, parent 2, branch 4.

Cause, from reading the code: ast_sizeof_expr_value() used to return the size of the
array element (a pointer) for any number of subscripts. 2152debb leaves that path when
there are more subscripts than dimensions, and falls through to
ast_expr_type_for_sizeof(). The type there has lost the third pointer level (the limit of
BUG-323) or the row (a pointer to an array inside an array), so the size is that of the
innermost element.

Weight: (b) matters little in practice, because the value forms of such arrays are mostly
rejected on both builds (`q[1][0][1]`, `p = q[1][0]`). (a) is plain valid C.

## Wrong on both builds, not blocking, not found in compiler-bugs.md

### 2. Rows behind an array of pointers to an array

For `int8_t (*q[2])[5]`: `sizeof q[1][0]` is 5 in clang, 1 on the branch, 2 on the parent.
`sizeof *q[1]` is 5 in clang and 1 on both. As a member (`char (*m[2])[2]`),
`sizeof s.m[1][0]` is 2 in clang and 1 on both. BUG-318 is near but does not name them.

The CHANGELOG line of BUG-351 ("`sizeof t[1][0]` of an array of pointers is the size of
the element pointed to") is therefore not true for an element that is a row, nor, with one
more subscript, for three-level pointers.

### 3. Internal error for an array of pointers to an array before a variable-length array

    int f(int n) { char (*q[2])[5]; char p[n]; return 0; }

clang accepts it. Both builds stop with `dcc: fatal: internal: function has more locals than
its frame scan counted` (q/f.c). Each declaration alone, and `char (*q)[5]; char *p[n];`, pass.

### 4. An array of pointers to an array cannot be subscripted

`char (*q[2])[2]; q[1] = m; printf("%d", q[1][0][1]);` is rejected on both builds (DCC-E1002,
q/h.c), and so is `p = q[1][0]` (DCC-E0920, q/g.c). With `memcpy(d, q[1][0], sizeof q[1][0])`
the program compiles on both and copies wrong bytes on both (q/c.c: clang `3 4`, branch `0 9`,
parent `0 0`).

## Item 1, the overlap check, and 46e0dee2

No fault found. Read: the scope ends are known when the declarations are replayed, so the
early return for an open scope did not give a wrong share in any program. "No object" only
makes the code use the variable by name.

46e0dee2: mir_binding_declaration() keeps an index and not a pointer, so a realloc of the
declaration table does not make it stale. Each new binding sets its id to 0; the binding
count and the declaration table are both reset in mir_begin_function(). A published entry
cannot be published again (fatal), and NULL is not stored. The new column grows with the
other two and is freed with them. mir_remove_object() changes objects only, not ids.

## Item 2

No fault found. Both fused forms that accept a phi (mir_binary_is_selfstore_incdec and
mir_binary_is_selfstore_small_adjust) now ask the same question as the place that gives the
phi its home. I found no other place that takes a phi for memory without that check. This was
not an exhaustive reading of dcc_mir_spilled_cfg.c.

## Documents

- The tests of BUG-321, 326, 334, 338, 339, 341 to 347, 350 and 351: the branch prints what
  clang prints, the parent is wrong or rejects them, and the baselines equal clang.
- BUG-352 to 354: rejected on both builds with the codes given.
- Finding 5 of review 7 (glw.c with -gline) no longer shows: `a` is reported at `frame -6`.
- The BUG-351 row and CHANGELOG line claim too much (finding 2).

## Tested

Method: .mac of both builds compared. The programs that differ, or that only the branch
accepts, were run against clang with address, undefined and, except in the first runs, memory
sanitizers; branch with peep on and off, parent without peep.
sc.py and ph.py are my own generators (item 1: late first use, shadowing, all scalar types,
structs, arrays, VLAs, statics, registers, goto, switch; item 2: joins followed by an update,
with VLAs, parameters and pads of 100 to 200 bytes).

| Set | Compared on | Programs | Differ | Only branch accepts |
|---|---|---|---|---|
| nbt.py 1101 | 2152debb | 1500 | 200 | 0 |
| nba.py 1102 | 2152debb | 1500 | 122 | 0 |
| nb.py 1103 | 2152debb | 1000 | 15 | 0 |
| sc.py 2001 | 2152debb | 2500 | 588 | 0 |
| ph.py 2002 | 2152debb | 2000 | 143 | 0 |
| gb2.py 3001 | 2152debb | 900 | 11 | 160 |
| gsc3.py 3002 | 2152debb | 900 | 106 | 97 |
| gen_hid.py 3003 | 2152debb | 900 | 121 | 124 |
| sz.py 3004 | 2152debb | 1000 | 71 | 129 |
| sc.py 2101 | 46e0dee2 | 2200 | 478 | 0 |
| ph.py 2102 | 46e0dee2 | 2500 | 202 | 0 |
| nbt.py 1201 | 46e0dee2 | 800 | 126 | 0 |
| sz.py 3104 | 46e0dee2 | 500 | 25 | 66 |

- No program is rejected by the branch alone. All programs that differ or are new were
  run; 1077 of them, left over from the 2152debb sets and sc.py 2101, on 46e0dee2. None is
  right on the parent and wrong on the branch. Finding 1 came from programs by hand.
- Programs dropped: those the host sanitizers stop (undefined reads or a rejected `&` of a
  register variable in sc.py). Four that differed from clang on both builds are faults of the
  generator: two read an uninitialized value, two print an address.
- 360 programs with equal .mac were run too (ph.py 230, sc.py 130): 342 right, 17 dropped by
  the host, one takes the address of a register variable and is rightly rejected.
- DCC_BIND_AUDIT=1 stopped with `type bound=33 live=2` on programs of gb2.py, which are right
  without it. Known and accepted.
- Options on 46e0dee2: 114 differing programs with -fstack-check, peep on and off, all right;
  the same with -c, -g, -gline and -fno-narrow compiled only, none rejected.
- Compile time on 46e0dee2, ten shapes of 60 to 960 blocks reusing one name, three of them
  repeated with up to 1400: no added growth. User time at 960 blocks: 0.792 s against 0.798 s
  (one initialized variable per block), 0.128 against 0.125 (all inside one outer variable),
  0.169 against 0.160 (outer read late). At 1400 two shapes hit
  the MIR size limit, on both builds.
- Not done: the test suite, size and cycle checks; the scaling script of the repository.
