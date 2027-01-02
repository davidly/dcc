BLOCKING (speed only, by the strict rule "parent correct, now slower"; no wrong, refused or crashing program found)

# Landing 7, third review

Tree: ~/dcc-wt/stk. Most runs used HEAD fabaa1e8. The branch was rebuilt during the review (HEAD f37aefcf, landing 5e4caead);
the two differ only by one CHANGELOG.md line. The minimal programs below were run on the new binary.
Parents: par (b7c28776) and l6 (5582c21a) gave the same numbers wherever both were run.

## S1 (blocking by the rule): a local cast to an integer, then `+`/`-`, inside an index or under `*`

```c
#include <stdio.h>
typedef int (*F)(int);
int dbl(int a) { return 2 * a; }
F x = dbl; int tb[4] = { 7, 8, 9, 10 };
static inline int f(F f) { F l = f; return tb[(int)l - (int)x]; }
int main(void) { int i, t = 0; for (i = 0; i < 3; i++) t += f(x); printf("%d\n", t); return 0; }
```

| | parent | stk |
|---|---|---|
| result | 21 | 21 |
| cycles, peep | 7051 | 7813 |
| cycles, nopeep | 7727 | 8486 |
| MAC lines, peep | 90 | 112 |

Same with `tb[(int)((char *)l - (char *)x)]`, `tb[(int)l - (int)x + 1]`, `*(pa + ((int)l - (int)x))` and
`tb[n() ? (int)l - (int)x : 1]`. Right and not slower: `tb[((unsigned)l >> 2) & 1]`, `% 3`, `!= 0`, `== x`.

Cause: dcc_func.c, inline_local_reaches(). AST_CAST falls into `default` and passes `outer` on, and AST_BINARY keeps it
for `+` and `-`. The index count therefore goes through the integer cast to `l`, and the body is not expanded.
Suggestion (not tried): a cast to a non-pointer type sets `outer` to 0. Check `*(F)(int)l` after it.

I did not report this in review 2; my probes there had no integer arithmetic on the local.

## S2 (same rule, contrived): `*l` whose value is discarded

`return (*l, 1);` 5014 -> 5971 cycles (peep), 66 -> 89 lines. `(void)*l; return l == x;` 5923 -> 6463, 88 -> 102 lines.
Also `*l;`, `*(*l, pa)` and `((*(c ? l : x)), 1)`. The parent was properly right here: nothing uses the value.
Cause: the same function. The first operand of a comma, a cast to void and an expression statement start at 0, so the
`*` itself counts as 1. I would accept this one.

## S3 (same rule, contrived): `sizeof` of a call through `&*f` of an inline parameter

`static inline int16_t f(F f, ...) { return (int16_t)sizeof((&*f)(1)); }`: 7811 -> 8081 cycles (peep), 40 -> 87 lines.
`sizeof((&**g)(1))`: 7811 -> 8259, 40 -> 103. The function is no longer expanded. The same expressions in a plain
function are equal, and so are `sizeof((*f)(1))`, `sizeof(f(1))` and `sizeof(&*f)`. I did not trace the cause.

## Slower, but not counted

`*l` used as a truth value or compared (`!*l`, `*l ? 5 : 6`, `if (*l)`, `*l == *x`) costs about 400 to 1100 cycles more.
The parent read code bytes and was right only by luck; stk is right.

## What was checked

- **R1 fixed.** 112 programs, peep and nopeep: variable, constant, enum, `sizeof`, cast, character-constant and empty
  dimensions, one and two, as parameter, middle parameter, local and global. 0 worse, 15 fixed. 19 are refused in all
  trees with the same message: local variable bounds, and bounds that are expressions in the last dimension (`[2][n + 0]`, `[2][g(n)]`).
- **R2 fixed.** 495 call forms, peep and nopeep: tables, members, rows, `**` of returned pointers, `&**`, `***`, struct,
  long and pointer returns, void, constant and `?:` arguments, struct assignment and K&R argument. 444 equal and no
  slower, 42 fixed, 0 worse, 0 slower; 9 probes were invalid.
- **R3 table.** All results right. Every line of the review 2 table (`tb[!l]`, `tb[l ? 1 : 2]`, `tb[l && l != inc]`,
  `*(l ? pa : pb)`, `*(l, pa)`, `ap(y[!l], 3)`, `ap(&*l, 3)`, `sizeof(l(3))` and so on) is no slower than the parent.
- **Missed bodies: none found.** 470 inline bodies, peep and nopeep, including negative `outer` (`(**&l)(3)`,
  `ap(**&l, 3)`, `*(&l)[0]`, `(*&*l)(3)`, `*(0, &l)`, `*(c ? &l : &x)`, `*(F *)&l`), comma, `?:`, casts and `sizeof`:
  123 fixed, 0 wrong. Two random sets of 600 programs (3 inline functions each; first set peep, second peep and nopeep):
  0 wrong. One build failed while stk was being rebuilt; it passes now.
- **Random set, speed.** 42 of 600 slower. By reading, all are S2, S3 or `*l` as a truth value.
- **Corpus.** 1226 files from tests/, each with no option, `-g` and `-gline`: the output is the same as in par except for
  tbug390 and tbug445 (expected), and the files that par refuses (tsizety and the four new tests).
- **Compile time.** No new loop over the function; inline_local_reaches visits each node once per local, and
  array_dims_are_variable is bounded by the number of dimensions. By reading only, not timed.

## Same in all trees (not blocking)

- `return (int16_t)f == &*g[0];` (a cast function pointer compared with a pointer; clang only warns): refused, "unsupported return expression".
- `return (*p())[1][n - 1];` with `int (*(*p)(void))[2][n]`: refused, same message.

# Fourth review

BLOCKING: one fault (Q1), new in this rewrite. S1 and S2 are fixed.

Runs started on 827a81b7; the branch was rebuilt meanwhile (52ecf18d, same src/). All the faults below were rerun on 52ecf18d.

## Q1 (blocking): a discarded assignment hides `*l` on its right side

```c
#include <stdio.h>
typedef int (*F)(int);
int dbl(int a) { return 2 * a; }
F x = dbl, gl;
static inline int f(F f) { F l = f; gl = *l; return gl(3); }
int main(void) { printf("%d\n", f(x)); return 0; }
```

- clang: 6 (the program run had three calls and expects 18). par and l6: refused, "incompatible integer to pointer assignment".
- stk, peep and nopeep: compiles, then the program hangs or jumps to a wrong address (timeout).
- Cause: dcc_func.c, inline_local_reaches(). AST_EXPR_STMT, a void cast and the first operand of a comma start at -1, and
  AST_ASSIGN passes that on to its right operand. `gl = *l` then counts -1 + 1 = 0, so the body is expanded and `*l`
  reads code bytes. The value of the assignment is discarded, but the value of the right side is stored.
- Same for `gl = *l, 1`, `(void)(gl = *l)`, `gl = (0, *l)`, `gl = c ? *l : x`, `*gp = *l`, `ga[1] = *l`, `a = b = *l`,
  `*(F)((intptr_t)*l + 0)`, and with `F *l`: `gl = **l`, `gl = *l[1]`, `*l = *l[1]`; also inside if, `,` and `?:`.
- Fix, tried in a private copy outside the repo: before `first` is computed,
  `if (n->kind == AST_ASSIGN && outer < 0) outer = 0;` (my copy also did this for AST_COMPOUND_LITERAL; no program needed it).
  With it all 49 programs are right, and a second random set with assignments (250 programs, peep) went from 5 wrong to 0.
- Suggested test: `F l = f; gl = *l; return gl(3);` in tests/tfnrev.c.

## Right

- S1 and S2 programs: right and no slower, except the two forms under "Slower" below. Review 2 table: right and no slower.
- 822 inline bodies, peep and nopeep: `*(F)(intptr_t)l`, `*(F)((intptr_t)l + k)`, nested pointer and integer casts, `&` and
  `[]` between them, `|`, `&`, `^`, `-`, `~` on the integer, comma, void, `?:`, struct compound literals, `F *l`, `F *q = &f`.
  Wrong only through Q1.
- 380 statement bodies, peep: expression statement, void, comma, if, else, for (all three parts), while, do, switch, `?:`.
  Wrong only through Q1. Discarded calls such as `(void)ap(*l, 3)` and `*l, ap(*l, 3)` are right.
- 500 random programs with integer casts and commas but no assignment of a function pointer, peep and nopeep: 0 wrong
  (9 invalid on the host).

## Slower than the parent, results right (by the letter also blocking; I would accept them)

- `*(int *)((intptr_t)tb + ((intptr_t)l - (intptr_t)x))`: 7022 -> 7784 cycles (peep), 98 -> 121 lines; same with `[1]`.
  The pointer cast above sets `address`, so the integer cast no longer resets `outer`.
- `*(unsigned char *)l`, `((unsigned char *)l)[0]` (reading code bytes, an extension): 5207 -> 6110, 78 -> 102 lines. Not a
  fault of this rewrite as far as I can see from the code; I had not tried it before.
- `!*l`, `dg((intptr_t)*l)`, `(F)((intptr_t)*l + 0) == x` and 6 of the 500 random programs: these use `*l` as a value, which
  the parent got right only by luck. For the random ones this is by reading the sources, and not all of them show it clearly.

## Same in all trees (not blocking)

- Compound literals `(F[]){ *l, x }[0]`, `*(F[]){ l }` and `(F){ *l }`: refused.
- `gl = (F)*l`, `gl = (F)(intptr_t)*l`, `gl = (F)(0, *l)`: wrong in par too. Q1 is the cause in stk; the same fix makes them right.

# Fifth review

NON-BLOCKING ONLY. Binary: stk 74daa965, built 19:25, unchanged during the whole run. Compared with par and clang, peep and nopeep.
My old probe files were deleted, so the Q1 and S1/S2 programs were written again from the lists in this report; the random generator is new.

- **Q1 fixed.** 61 programs (the failing forms of the fourth review and their statement contexts): all right.
- **S1/S2 and the review 2 table.** 35 programs: right, none slower in cycles. The two accepted slower cases were not rerun.
- **Random programs with assignments.** 600 new seeds, 2 inline functions each, with assignments, compound literals, comma,
  casts, loops, switch and nested declarations: 0 wrong, 0 newly refused. 12 are invalid on the host.
- **Other nodes below a discarded value.** 453 programs: `++`/`--` with an index that uses `*l`, unary `+ - ~ !`, `&` of an
  index or member, members, casts, `?:`, compound assignment, struct and nested compound literals, for headers, nested
  blocks with declarations, labels and goto, `F *l` and `F *q = &f`: 0 wrong, 0 newly refused. 1 does not end on the host.
- **By reading.** No other node lets -1 reach a value that is used. `[]` adds one, so its index starts at 0 at least, also
  under `&`; calls, `&&`, `||`, `!`, `~` and the other binary operators reset; `+`, `-`, members and the arms of `?:`
  pass -1 on, but their value is discarded with them; `++`/`--` cannot apply to a function.
- **Slower, already accepted.** 2 of the 453 and 2 of the 600 programs, by 440 to 1010 cycles: all use `*l` as a truth
  value or in `*l == *x`, which the parent got right only by luck.
