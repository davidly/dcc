BLOCKING - 8f7042d3 (parent for comparison: main 17b23f56)

Two valid programs are right on main and wrong on the branch, with and without the peephole
optimizer. Findings 1, 2 and 3 of the first review are repaired in all programs of that review.
Own builds of both commits were used (rv-s6l, rv-s6l-p, removed now).

## BLOCKING 1: a fact about a name is used for a nested object of the same name

    int f(void)
    {
        register int r;
        int m;

        m = 9;
        r = 0;
        while (m > 6) {
            m--;
            {
                int m = 3;
                r = m - 5;
            }
        }
        return r;
    }

Right is -2 (clang, main); the branch returns 254. Facts are kept by spelling. After `m--` the
branch keeps "m is at least 6" (new: main forgot the fact at a decrement), and the inner `m`
takes it. Its initializer 3 fits a byte, so nothing refuses.

The same cause gives a wrong value on both compilers in these forms, `m = 9;` before each:

    { int m = 3; r = m - 5; }                  { uint8_t m = 3; r = m - 5; }
    { static int m; r = m - 5; }               { int m = 0; m--; r = m; }
    for (m = 9; m > 6; m--) { int m = 3; r = m - 5; }       int a[3] in place of r

Suggested fix: forget the facts about every name that a block or for declares, on entry and on
exit; or refuse the proof when a nested declaration has the name of a member.

## BLOCKING 2: newly narrowed arrays reach a wrong frame read

    int f(int n)
    {
        int a[3];

    again:
        if (--n > 0)
            goto again;
        a[1] = a[2] = 9;
        return a[1] * 10 + a[2];
    }

Right is 99 (clang, main); the branch returns 0. The proof is correct, but main did not narrow
`a` (a chained assignment had no bound), and the byte code for it is wrong: the value is read
from a slot far outside the frame, for example `ld l,(ix-72)` in a frame of 8 bytes, where
nothing was stored. The generator fault is in main too, without any narrowing:

    int f(int n)
    {
        unsigned char a[3];

    again:
        if (--n > 0)
            goto again;
        a[2] = 9;
        return a[2] * 10 + a[2];
    }

Main and the branch return 0 instead of 99. Needed so far: a function with a goto, a constant
stored to an element of a byte array, and two reads of the element. A `do`, `while` or `switch`
in place of the goto is right, so is a struct of bytes, a byte scalar, or a word array with the value 300.
`int a[3]` with `a[2] = 9; a[1] = 9;` is narrowed and wrong on both. This is a serious bug of
its own and should be repaired first; the narrowing then needs no change.
Of 216 crossings of chained assignments, 8 are right on main and wrong on the branch, all with
`a[1] = a[2] = 9` or `b[1] = a[2] = 9` after a label.

## Still narrowed wrongly, main too (non-blocking)

1. A static of a nested or the same block, declared after the narrowed name, keeps its facts over
   a recursive call. `shared` is set only for a dependency that find_local or find_global knows:

       int f(int n)
       {
           register int r;
           r = 1;
           { static int s; s = 9; if (n) f(0); r = s - 5; s = 1; }
           return r;
       }

   f(1) is -4, both return 252. The same with `static int s;` directly after `r`, and with `int a[3]`.
2. A function pointer that hides a function without parameters: the bound comes from the function.

       int seven(void) { return 7; }
       int big(void) { return 750; }
       int f(void) { register int r; int (*seven)(void); seven = big; r = seven(); return r; }

   Both return 238. The same for a parameter, an outer local and a nested block.
   narrow_expr_bound calls find_global with the spelling; it should ask for the symbol of the node.
3. The store to a word that is not narrowed may change the sign, because `wide_only` leaves a signed word
   out although the arithmetic is unsigned or long:

       int16_t x, y; register int r;
       y = 20000; x = y + 30000u; r = x % 7;       right -3, both 253

   Also `y + 30000L`, and `y = 32767; z = 200; x = y + z;` with an unsigned `z`.
4. Compound literals are not in the walked tree, so writes and escapes in them are not counted:

       s = (struct S){ r = 300, 2 };      s = (struct S){ ++r, 2 };     with r = 255 before
       s = (struct S){ a, 2 }; s.x[1] = 300;      a[1] = 5; ((int *[]){ a })[0][1] = 300;

`a[1]++;` and `a[1]--;` as statements also stay wrong (BUG-376, its program has this form).

## Valid narrowing lost against main

No existing test: of 943 tests only tnarenum and tnarinit are larger, and there main is wrong. Of the
680 forms 48 differ, all wrong on main. The slow loops of the first review (`uint8_t v`, `'a' - 91`)
have the code of main again. Remaining, instructions branch / main:

| Program (`r` register int, `a` int array) | Count | Narrowing of main |
|---|---|---|
| `r = 5; for (int r = n; r < 3; r++) n += 2;` | 75 / 73 | provable (the inner name hides) |
| `r = 5; { int r = 700; n += r; }` | 60 / 61 | provable, no cost |
| `_Bool e = n; r = e;` | 65 / 65 | provable by type; an array would pay |
| `int e[2] = {1, 2}; r = e[1];` | 66 / 67 | provable, no cost |
| `int e = ub[1]; r = e;` (unsigned byte array) | 61 / 61 | provable by type |
| a local that hides an enumerator over 255 | 58 / 59 | provable, no cost |
| `_Bool n; n = 2; a[1] = n / d;` | +5 | provable: a _Bool holds 1 |
| `int x; x = 5000; y = 9; a[1] = x / y;` and the forms of BUG-375 | +1 to +5 | wrong on main |
| `r = k - 6` (k is _Bool), `while (r--)` followed by a read, `a[0] = r - 2` in a loop | +4 to +9 | luck |

In random programs of count-down loops many get larger. Three were reduced: one is provable
(`n = 2` on a _Bool), two are luck. The others were not classified one by one.

New narrowing is not always a gain: `r = 199; while (r > 1) { r--; r--; n++; }` was refused by main
and is narrowed now, 95 against 88 instructions and 25,924 against 24,777 cycles.

## Passes, crashes, audit

- "frame scan counted" is gone for a block extern that is defined later, in all forms tried (scalar,
  array, function, unsigned byte, nested and direct).
- DCC_BIND_AUDIT=1 gave no message over the tests, the 680 forms, the crossings and the random programs.
- 28 unusual initializers (division by zero, casts that declare an enum, statement expressions,
  offsetof forms, broken text) give the same messages as main.

## Compile time

No worse class. The parser stops deep nesting (100 nested statements pass, 200 do not), so the scan
per level is bounded. Twelve narrowed names around 30 nested ifs, for 100, 200, 400, 800 statements:
branch 0.221 0.314 0.197 0.307 s, main 0.139 0.187 0.059 0.109 s; around 28 nested loops
0.101 0.166 0.160 0.283 against 0.072 0.106 0.052 0.105. So up to 3 times main there, and linear.
Long blocks, else chains, switches, comma lists and many small functions: at most 22 % over main.

## Other faults of both compilers seen on the way

- One random program (gen3 seed 902, k0006, function f0, second call: 320 expected, 263 on the branch,
  7 on main) is wrong on both and was not explained; it contains labels.
- gen3 seed 901 k0144, seed 902 k0154 and k0248 reduce to a chained store to an element in a
  function with a label, like BLOCKING 2.

## What was run

- 943 tests and 680 forms: generated code compared; different forms run against clang.
- Random programs: 1200 with count-down loops, guards, hidden names, switches and jumps (new
  generator gen3.py, seeds 901 to 904), 300 of gen.py (41), 300 of gen2.py (42). Those with other
  code were run against clang: none right on main and wrong on the branch, 44 to 94 repaired per run.
- 72 programs by hand for hiding, statics, calls, types, compound literals and constant
  initializers; 35 for loops and lost narrowing; 171 programs of the first review; 790 crossings of
  the first review (all right but BUG-376); 216 crossings of chained assignments.
- Peephole optimizer on: only the two BLOCKING programs and the main bug under BLOCKING 2.

Not tested: the test suite, prepush, other hosts, separate modules, `-g`, sanitizer build of this
commit. Random programs with equal code were not run against clang.
