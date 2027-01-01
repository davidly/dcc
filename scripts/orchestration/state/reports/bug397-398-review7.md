VERDICT: NON-BLOCKING ONLY

The verdict is for the third look (2dd98ff8, last section). The second look (dba06380) was BLOCKING: B16 and B17, both fixed since.

Reviewed: 118c2ae1 (HEAD of b397, `git show HEAD` only), against main 710e615c (b397p). `./dcc` reports 118c2ae1.
Work: `v8/` (generators gen, genl, gens, genls.py; -g driver dbg.py; hand cases h/, k/, j/; error cases e/).

B15, N17 and N18 of review7 are fixed. I found no regression in this commit.

# Decision for you: N20 matches the letter of one BLOCKING rule

`v8/h/xidx3.c` is rejected by main and now compiles to a wrong value. I call it a NOTE because the
wrong value is an old bug that main has too (`xidx.c`, the same function without `h`). This commit only
removes the unrelated error that hid it. If you apply the rule by its letter, it is BLOCKING.

    static int x[2] = {2, 2};
    static int f(int n, int o[x[0]++], int (*h)(int a, int z[a++])) { return n; }
    int r = f(4, x, 0); printf("%d %d\n", r, x[0]);

| program | clang | main | branch |
|---|---|---|---|
| `h/xidx.c`: without `h` | 4 3 | 4 2 | 4 2 |
| `h/xidx2.c`: `h` is `(int n, int z[n++])` | 4 3 | 5 2 | 4 2 |
| `h/xidx3.c`: `h` is `(int a, int z[a++])` | 4 3 | undeclared identifier 'a' | 4 2 |
| `h/bksk.c`: bound `o[x[1] + n++]` | 10 2 | 9 2 | 9 2 |

- Cause (from reading): `param_array_bound_has_side_effect` stops at the first `]`, so a side effect
  after a subscript in the bound is not seen and the bound is never recorded.
- Proposed fix, not tried: count `[` and `]` there as it counts parentheses.

# Other notes

- N21, old, same in both trees: `int p[*&n]` is rejected, "expected ']' near '&'" (`h/amp.c`).
  A bound that starts with `*` is taken for `[*]`.
- The comment "Runtime array-parameter bounds are adjusted away ..." in dcc_func.c now stands above the
  comment of `g_prototype_params_only`, not above `param_vla_bound_states`, which it describes.

# What I checked

| set | valid programs | branch | main |
|---|---|---|---|
| r: inner prototypes everywhere | 400 | all right | 388 rejected, 12 wrong |
| l: fewer inner prototypes in the parameter list, none in the body | 400 | all right | 390 rejected, 10 wrong |
| s: only `p[i][j]`, so that main can compile it | 900 | all right | 767 wrong, 133 right |

All were compared with clang, peep and nopeep. Only the 133 programs that main has right can show a
regression. An earlier run of 300 is not counted: its only wrong results that I looked at were N20.

1. The flag. The only early return of `parse_funcptr_prototype_suffix` is before the flag is set, and
   the flag is restored after the loop. I read all its readers. Tested: function pointer parameters,
   nested ones, arrays of them, typedefs, struct members, casts, sizeof, K&R, block prototypes, functions
   that return function pointers, `long` and `float` arguments through them, parameters after them
   (`k/a1.c`, `k/a2.c`, `k/a3.c`). No parameter was lost. Main is wrong on all three files.
2. The function's own bounds are evaluated once with inner prototypes before, after and between them,
   counted with a function that ticks (`k/a2.c`) and with `n++`. The exception is N20.
3. `tokens_may_change`: about 45 spellings of a change in the generators and 20 more in `j/miss.c`. None
   missed. By reading, `(n)++` can not be followed by an identifier or `(`, and `(3) & n` can not be an
   address whose value is used.
4. `-g` and `-gline`: 244 programs built and run both ways. All are right except N20 and N21, which fail
   without `-g` too. `-gline` code equals the plain code in every program that builds. `-g` code differs
   from plain code, on main as well, because `-g` uses conservative code. No `#row` name appears in the
   debug records of trowlen.
5. 18 malformed or odd sources, each plain, `-g` and `-gline`: no crash, no hang. `e17` stops with
   `MIR emission is required` in both trees (BUG-422).
6. N17: the .mac files of z1, z4 and z6 of review7 are equal to main's, apart from the version line.

Not run: the full suite, prepush, compile-time scaling.

# Faster or smaller Z80 (nopeep output of dcc, counted from timings)

1. `push hl` / `pop hl` side by side before `ld de,2` in `p[1][1]`: 21 cycles, 2 bytes.
2. `ld (ix-2),l; ld (ix-1),h; ld l,(ix-2); ld h,(ix-1)`: the reload is not needed, 38 cycles, 6 bytes.
3. `push hl; ld e,(ix+4); ld d,(ix+5); pop hl`: DE can be loaded without saving HL, 21 cycles, 2 bytes.
4. `ld de,2; add hl,de` -> `inc hl; inc hl`: 9 cycles, 2 bytes.

dccpeep may already remove some of these; I did not check.

# Second look: dba06380 (`git diff 118c2ae1 HEAD`)

The change does what N20 asked for. But bounds that were skipped before are now built, and two kinds of
program that main compiles right no longer work.

## B16 (BLOCKING): a bound that needs a temporary stops the compiler

`v8/dh/clit.c`, and `v8/dh/sres.c` with a struct result:

    static int first(int *p) { return *p; }
    static int f(int n, int o[x[0] + first((int[2]){ 2, 3 })]) { return n + o[1]; }

    static int f(int n, int o[x[0] + st(1).a[1]]) { return n + o[1]; }

| program | clang | main | branch |
|---|---|---|---|
| clit.c, sres.c | 6 | 6 | `dcc: fatal: internal: function has more locals than its frame scan counted` |
| clit0.c, sres0.c: the same bounds without `x[0] +` | right | rejected | rejected, same message |

- So the cause is old, but the delta makes it reachable for programs that main builds.
- The same expression in the body of the function works (`sres1.c`, `sres2.c`).
- Cause (from reading): the sizing scan calls `scan_function_body()` only. The bounds are built later, in
  `begin_function_mir`, so a local that they add is not in the frame size.
- Proposed fix, not tried: walk the recorded bounds in the sizing scan too, before the body. That would
  also make clit0 and sres0 compile.

## B17 (BLOCKING by the rule, very unlikely in practice): the 13th bound is dropped

`v8/dh/lim13.c`: `f(int n, int o0[x[0] + id(1)], int o1[n++], ... , int o12[n++])`, returns n.
clang 16, main 16, branch 15.

- Only 12 bounds are recorded (`MAX_ARRAY_DIMS`), the rest are dropped without a message. Main did not
  record the first one, so its 12 `n++` fitted. `old13.c`, 13 times `n++`, is wrong in both trees.
- Proposed fix, not tried: size the list for the number of parameters, or stop with an error when it is full.

## Notes, old, the same in both trees

- N22: a `static inline` function that is inlined does not evaluate its bounds at all:
  `static inline int f(int n, int o[n++]) { return n; }` gives 4, clang 5 (`dh/i1.c`). Without `inline` it is
  right (`dh/i2.c`).
- N23: a call is seen only when `(` follows a name. `o[tab[1](3)]` and `o[(*fp)(2)]` are not evaluated;
  `o[fp(3)]` is (`t2/tab.c`). Fix, not tried: `(` after `]` or `)` is a call too. Do B16 first, as this
  records more bounds.
- N24: in a K&R definition whose declarations are in another order than its name list, dcc evaluates the
  bounds in the order of the declarations, clang in that of the names (`t2/kro.c`). I did not look up
  whether C fixes this order; I would leave it.
- `p[][x[y[0]]++]` and `o[x[0]][y[1]++]` as row lengths are rejected with E0601 in both trees. `p[x[y[0]]++][n]` works.

## Checked

| set | programs | result |
|---|---|---|
| d: bounds with effects, 1 to 6 per function | 800, 765 valid | 754 right, 11 wrong, all N22. Main has 5 right |
| d4: bounds without a visible effect, so that main is right | 300 | 266 right, 34 rejected, all B16. Main has all right |

- All against clang, peep and nopeep. Set d has plain, K&R, `static inline` and recursive functions,
  nested subscripts, calls in subscripts, `static` and `const` bounds, struct members, strings, casts,
  ternary and comma. It prints every array and an order-sensitive log of the calls, so a bound that is
  evaluated twice, not at all or out of order is seen. Without `inline` the 11 are right (`n11/`).
- `dh/ord.c` checks the order by hand, with recursion. It differs from clang only in N24.
- `-g` and `-gline` on 151 programs: the same results as plain. Two are B16, one is N24, and two have
  endless recursion on the host as well. `-gline` code equals plain code wherever it builds.

Not run: the full suite, prepush, compile-time scaling.

# Third look: 2dd98ff8 (delta from dba06380)

NON-BLOCKING ONLY. B16 and B17 are fixed (v8/dh: clit, clit0, sres*, lim13, old13). No regression found.

## Finding

N25 (note, no real program): with 193 bounds with side effects the compiler stops with the clean fatal
"too many array bounds with side effects in the parameters"; main accepts the definition and drops bounds
(v8/lim/d193.c, 192 is accepted: d192.c). No such function can be called directly: a call with 17 arguments
already fails on both compilers ("MIR emission is required", v8/lim/c17.c).

`scan_param_vla_bound_temporaries` does not save g_decl or the integer suffix flags as
`scan_vla_bound_temporaries` does. I found no effect of this (v8/t3/qual.c: const and volatile literals and
UL/U constants in the last bound, followed by plain declarations and constants in the body).

## Checked

- v8/gen5.py, sets v (696 programs) and v3 (442), nopeep and peep against clang: compound literals (arrays,
  designators, struct, string, nested, scalar), struct results (direct, nested, by value, 48 bytes, float members), sizeof
  of literals, inline calls with side effects in the arguments, long and float, ?: and &&, macros over two
  lines; up to 5 bounds plus p[][n]; prototyped and K&R; recursion with the callers' locals
  checked; literals and struct results also in the body, in for headers and inner blocks.
  599 of 696 and 442 of 442 right. The other 97 are rejected with "expected ']' near '('" because a bound
  starts with `*(`, which is N21 / BUG-425.
- v8/gen6.py, set v2 (904): the same bounds behind `x[0] + `, which main skips, effects not printed, so main
  is right. Branch right in all 904.
- v8/t3: qual, addr (n changed through &n, n used by a later p[][n]), glob (prototypes inside and after,
  VLAs in the body), line (#define/#undef and comments inside bounds, __LINE__), deep (10 levels of recursion). All right.
- -g and -gline: 178 programs run; all that build match clang except i1 (-gline only, N22) and ord (N24),
  both wrong on main too. -gline code equals plain code.
- -fstack-check: about 250 programs built with -g and -gline, and 146 random ones without debug. No false overflow, all right
  except those two.
- Frame size: I built dba06380 in scratch. Over tests/*.c, v6/z* and v8/d4 (1305 files) the code is identical,
  except 35 files that dba06380 failed to compile. Functions without such bounds therefore keep their frame.
