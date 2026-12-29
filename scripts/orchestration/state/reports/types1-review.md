BLOCKING

# Review of landing 1 of the type table (c34d8f3a..72d30555)

One fault blocks (F1). It has a small fix, tried in a scratch build. All other findings do not block.

## F1 BLOCKING: a program with exactly 255 structs is refused if one is a block-scope struct without a tag

`src/dcc/dcc.h:78`, check in `src/dcc/dcc_types.c:565`, cause in `merge_local_anon_struct` (`dcc_types.c:769`).
Every pass over a function files its anonymous struct as a new entry, then drops it for the entry of the first pass.
So the table needs one free entry for a moment. With MAX_STRUCTS 255 the later pass stops, although 255 ids are enough.

    python3 -c "print(''.join('struct T%d { char c; };\n'%i for i in range(254))+
    'int main(void){ struct { char c[9]; int k; } a; a.k=3; a.c[1]=1; return sizeof a + a.k + a.c[1]; }')" > anon254.c

| | parent | head |
|---|---|---|
| 253 + 1 anonymous | right | same output |
| 254 + 1 anonymous | exit 0, code identical to the 253 case, so right | `dcc: fatal: too many structs` |
| 254 + 1 with a tag | right | same output |

Fix that works in a scratch build: keep 256 entries, let only a block-scope anonymous struct take the 256th, and refuse it
if it is still the 256th after the merge.

    if (nstruct_defs >= MAX_STRUCTS - !(anonymous && tag_scope_depth() > 0)) fatal(...);   /* add_struct_def, MAX_STRUCTS 256 */
    if (sid >= MAX_STRUCTS) fatal("too many structs");                                     /* after merge_local_anon_struct */

With it anon254, named254 and both 255-struct programs give the parent's code, and too-many-structs.c is still refused.
Add anon254 as a test.

## F2 A 256th struct that did no harm is refused too (the announced BUG-381)

255 structs and then `struct Op; struct Op *mk(void);` used only through the pointer, or a 256th struct that nothing uses:
the parent exits 0, the head refuses. This is the announced change, so it is not counted as blocking. 255 is the right number of ids.

## F3 The table loses pointer levels of the first file-scope declarator and of parameters

`ct_base()` (`dcc_ctype.c:166`) rebuilds the pointers from the type code, which stops at two. Callers: `dcc_func.c:3693`
(first_ctype) and `dcc_func.c:2067`. The audit cannot see it, because the code is the same.

    typedef int A[3]; typedef A *PA;
    PA **p4;        /* table: pointer to pointer to array 3; one level lost */
    PA q0, **q4;    /* table: pointer to pointer to pointer to array 3; right */
    int f(PA **z){return 0;}   /* z: one level lost */

Also `int ***i3;` at file scope and `char ***ppp` as a parameter: two levels (seen by printing every entry in a scratch build).
As a local or a member the same declarations are right. Landings 2 and 5 rely on this: read the base with `parse_base_type()`
there, or count the stars.

## F4 A bound that names an earlier parameter is read against the file scope

`ct_read_function` (`dcc_ctype.c:241`) does not declare the parameters.

    char n[9];
    int g1(int n, int (*a)[sizeof n]) { return (*a)[1]; }

Type of g1 in the table: function(int, pointer to array 9 of int). Right is 2, and the entry of the parameter itself says 2.
The audit compares only the result of a function, so it is silent. Matters for landing 7.

## F5 Parameters after the 16th are dropped from a function type

`dcc_ctype.c:264`. `int m17(16 times int, char r)` gets the same entry as the function without `r`, which breaks "same index, same type".

## F6 In ordinary compiles g_base_ctype is wrong for typedefs of arrays, functions and rows

`typedefs[].ctype` is stored only under the audit (`dcc_func.c:3375`). Without it `A x;` gets the entry of `int`
(`dcc_types.c:1616`), while `ast_lookahead_siblings` (`dcc_ast_build.c:3773`) builds the array. Harmless now;
landing 2 must store it always.

Stale base: I found no path into a declarator with the number of another base. `parse_function_or_global`, `parse_typedef_decl`
and `parse_struct_definition` save it, the locals keep it in DeclBase, and implicit int sets it. `ast_lookahead_siblings`
leaves its own value behind, which is safe only as long as nobody reads the global after a look-ahead.

## F7 With DCC_CTYPE_AUDIT the output is not always the same

| What | Reproducer | Effect |
|---|---|---|
| g_anon_struct_counter is not restored | `int (*f(struct {int q;} *a))(void);` with -g | `__anon_1` becomes `__anon_2` in `;@dcc-struct` |
| tags only mentioned stay in the table (it is restored only if a body was seen, `dcc_ctype.c:384`), and the reader takes the outer list first | `int (*f1(struct A *a))(struct B *b);`, then both defined, with -g | A and B change numbers |
| the same on an error | `int f(struct *p);` with -g | one more `;@dcc-struct` (the program is refused anyway) |
| `ct_has_body` runs before asm_suppress_depth is raised | `int f(int a, ;` newline `int f2(foo x, char c = 'ab` | E0102 is printed before earlier errors; not twice |

Without -g the code was the same in all of these. Fix: always save the struct count and entries, the enum count and the
counter, and raise asm_suppress_depth before `ct_has_body`.

## F8 With the audit, nested or hostile declarators cost too much

| Input | parent and head | head with the audit |
|---|---|---|
| struct body in a parameter list, nested 14, 16, 18 deep | 0.00 s | 0.08, 0.30, 1.40 s: doubles per level |
| the same, 50 deep | 0.00 s | 12 s, then out of memory (6 GB limit) |
| `int ((((x))));` with 2000 parentheses | error, 0.00 s | same error, 0.12 s |
| the same with 20000 | error, 0.01 s | 3.6 s, then a crash (stack) |
| `extern int x[1][1]...` with 50000 bounds | error, 0.5 s | crash (stack) |

Struct bodies are read by `parse_struct_definition`, which starts the reader again for each member. If a later landing runs the
reader in ordinary compiles, all of these become blocking: it needs a depth limit and must not read a body twice.

`ct_hash`: array(t, c) and array(t + 1, c - 31) always have the same hash. No slowdown measured; a better mix is cheap.

## Seen in the parent too

`typedef int A[3]; int f(A z[2]){ return z[1][2]; }` compiles in the parent and loads a pointer from the row (`int z[2][3]` is right).
The audit reports z, and the table is right. I did not find it in compiler-bugs.md.

## What was measured

- Parent, head and head with the audit on all of tests/*.c and tests/diagnostics/*.c: stdout, stderr, exit code and .mac
  (without the version line) are the same, except too-many-structs. A third of tests/*.c again with -g, a third with -gline -module: the same.
- 250 mutated programs with -g (34 compile): head equals parent in all; the audit differs in 5, all of F7.
- 255 structs exactly, used in pointers, arrays, sizeof, members and parameters, and with an anonymous union member: right by _Static_assert, same as the parent.
- Ordinary compile time, parent / head: 2000 prototypes 0.007 / 0.007 s; 1000 typedef lines 0.004 / 0.004 s;
  500 typedefs, 240 structs and one list of 2000 declarators at most 0.003 s; 100, 200, 400 locals 0.06, 0.28, 1.47 / 0.06, 0.28, 1.54 s
  (this growth is the parent's). Nothing new is superlinear.
- The table by reading: growth copies before it frees, the buckets are rebuilt, no pointer into it is kept across a growth, and
  prototypes are compared by presence, count, variadic and content.

## Not checked

No generated program was run in an emulator; right code is concluded from identical code and _Static_assert. No sanitizer build. No tests of
int overflow of the table (it would take about 2^31 entries). prepush, check-compile-scaling.py and the other audit
variables together with DCC_CTYPE_AUDIT were not run.
