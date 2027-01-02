NON-BLOCKING ONLY (HEAD 7f5c67eb, see "Re-check of F1s" at the end; 8bd694ee was BLOCKING)

First verdict, for a96ee991: BLOCKING.

# Fourth review of bind/rows-ctype-4 (l3n a96ee991 against par bc7295db and clang)

BLOCKING by the letter of the rule only: one fault (F1), refused by the parent and
wrong now. Its cause is old and in both trees. If that counts as an old fault, the
verdict is NON-BLOCKING ONLY. Nothing that the parent compiles right is wrong or
refused now. Results are written change / parent.

## Refused by the parent, wrong code now

| | Program | Expected | Change | Parent |
|---|---|---|---|---|
| F1 | `typedef int A[]; A g={1,2,3}; int f(void){ extern A g; return sizeof g/sizeof g[0]; }` (also with an element struct, and with `A v={1,2,3};` in the same block) | 3 | 1 | refused (E0602 at `g[`) |

A loop `for(i=0;i<sizeof g/sizeof g[0];i++) s+=g[i];` stops after one element. `g[i]`,
`(*p)[i]` with `p=&g`, and the length after the block are right.

The same declarations with plain `sizeof g` give 2 instead of 6 in BOTH trees, and so do
`int g[3]; extern int g[];` at file scope and in a block. BUG-449 only makes the
typedef form reach this. It is in neither compiler-bugs.md nor tests/known-bugs.

Cause (read, no patch tried): a redeclaration without a length overwrites the known one.

- block scope: dcc_declarator.c ~843-860, `s->array_len = r->arrlen`, `s->dims[]`. `global`
  is at hand there, so its length can be taken when `r->dims[0] == 0`.
- file scope: dcc_func.c ~4498-4515, `s->array_len = arrlen` on an already declared symbol.
  `s->ctype` is overwritten too.

## Not blocking

| Program | Note |
|---|---|
| `A a={1,2,3}, f(void), *p=&a;` in a block | Accepted, clang refuses: `f` returns an array. The parent stops at the initializer, not at `f` |

## Old faults (same in both trees)

| Program | Expected | Both |
|---|---|---|
| `int g[3]; extern int g[]; sizeof g` (file or block scope) | 6 | 2 |
| `static inline int16_t g(S ***v){ S ***w=v; return (*w)[1]->v; }` (also `int8_t ***`, `uint8_t ***` with `*(*w)[1]` or `*w[0][1]`). Right with `int16_t ***`, without the copy `w`. All 43 wrong/wrong programs of the random runs are inline functions with such a copy | 22 | 2323 (the step looks like 1 byte instead of 2) |
| `typedef int16_t (A3)[3];`, `typedef int16_t (*(A2[2]))[3];` | accepted | E1104 |
| `typedef int16_t V[n];`, `int16_t a[][n], (*b)[n]` as parameters | accepted | E0401 |
| `typedef int16_t (*F(void))[3]; F f;` after the definition of `f` | accepted | E0804 |
| `(A){1,2,3}` with an open typedef; `C s=("abc")` | 3 elements; 4 | 1 element or refused; 1 |

## Z80 ideas (seen in tbug449 with the optimizer)

- `(*p)[1]` with `p=&v` stores the address in the frame, loads it back and reads through HL.
  The address is known: `ld l,(ix-6)` / `ld h,(ix-5)`.
- `q[i] += i; f(q[i])` computes `&q[i]` twice and reads the element again after the store.
- `i < 2` in a loop from 0 uses `ld de,32770` / `xor 128` / `sbc hl,de`. `i` is never
  negative: compare the low byte, or count down with `djnz`.
- A sum for a printf argument goes to `(ix-58)` and back because a later argument is
  loaded first. Pushing it at once saves 4 indexed accesses.

## Covered

| What | Programs | Result |
|---|---|---|
| E1 to E8 and relatives | 50 | all right now |
| Open typedefs (b, k) and other shapes (c, d, n), one access per program; b, c and k also with peep | about 440 | F1 only |
| New random generator: 1 to 4 declarators of one typedef, with function declarators mixed in; 13 places (global, local, static, extern, for, K&R, parameter, inline, inline with a copy, member, nested block, assignment, prototype then definition); typedefs in an inner scope; bounds with sizeof, casts, offsetof, struct and enum definitions | about 16,600, of which 3,600 with peep | nothing worse |
| mx.py, NTH=23, OFF 9 and 20 | about 3,200 | nothing worse |
| Assembler of both trees, default, -g, -gline | 2,500 x 3 | identical. -Os is an option of dccpeep only and was not run; dccpeep is unchanged and gets the same input |
| Inlined functions with `R *q` and `Q q` locals | 1 file, also -g | identical, so the new inline guard costs nothing there |
| Broken declarators and bounds, hand-made and by token changes | 1,855 | no crash, no hang, always a message; nothing refused that the parent accepts |
| Compile time: nested bounds to depth 64, up to 2,000 declarators, 400 open locals, one of 16,000 elements, 1,000 parameter lists, chains of 64 typedefs | 11 shapes x 4 sizes | no quadratic growth, same as the parent |

tests/tbug449.c: clean with clang -pedantic and the address and undefined sanitizers,
and with the local gcc in C99 mode. MSVC was not run; I see nothing in it that MSVC
refuses. CHANGELOG.md and compiler-bugs.md match what I saw, but the BUG-449 row does
not say that `sizeof` after a local `extern` is still wrong.

- -g describes the new locals with the right lengths.
- `_Generic` is not supported. I tried only one `_Alignof`, which both trees refuse.
- About 130 random programs had no clang result (a register address or a repeated
  enumerator in my generator). I compared only the two trees there.
- `l3n/dcc` was relinked while a run was going on. HEAD and the sources are the same, and
  the programs it disturbed were run again.

# Re-review of BUG-451

Commit 8bd694ee against par bc7295db and clang. BLOCKING by the same letter of the rule
as F1: the fix does not reach an array whose length comes from a string literal. F1 is
fixed for every other form I tried. Nothing that the parent compiles right is wrong or
refused now.

| | Program | Expected | Change | Parent |
|---|---|---|---|---|
| F1s | `typedef char C[]; C g="hello"; int q(void){ extern C g; return sizeof g/sizeof g[0]; }` (also `{"hello"}`, and typedefs of `const char` and `uint8_t`) | 6 | 1 | refused (E0602) |
| | the same with `char g[]="hello"; extern char g[];` or `char g[];`, file or block scope, also static; or `sizeof g` with the typedef | 6 | 1 | 1 (old fault) |

Right: `char g[6]="hello"`, `C g={'a','b',0}`, `char g[][4]={"ab","c"}`.

Cause (read, no patch tried): dcc_global_init.c:2063-2069 stores the length of the string
in `s->array_len` and `s->size` only. `s->dims[0]` stays 0, and declared_array_length()
reads `dims[0]`. Setting `s->dims[0] = n` there looks right when `dim_count == 1`. tbug451.c
has only `char text[6]`; add a `char t[] = "ab"; extern char t[];`.

Not blocking:

| Program | Change / parent | Note |
|---|---|---|
| `int g[3]; int g[]={1,2,3,4};`, `char g[3]; char g[]="abcdef";` | refused / accepted with length 4 and 7 | C forbids more initializers than elements; clang warns only. The new message is right |
| `int g[32767]; void f(void){ extern int g[]={1,2}; }` | fatal "too large to compile" / accepted | Invalid C (clang refuses). The initializer of a local extern is not refused and is now filled up to the length of `g` |
| `int (g)[3];`, `int (g[3]);` at file scope, `wchar_t g[]=L"hey"` | refused / refused | Old |

Covered: about 260 single-access programs (1 to 4 dimensions, typedef'd, pointers, function
pointers, structs, strings, static, extern, before and after the definition, shorter and
longer initializers, designators, locals, parameters and static locals hidden by an extern,
inline functions, lengths used in later bounds), most of them also with peep and with -g;
2,448 mixes of a first and a second declaration, mostly invalid: no crash, no hang, and a
message with every refusal. Clang refuses `sizeof` of an extern array that a local of the
same name hides; there dcc uses the length at file scope, which is harmless.

- -module with arrays never defined: same assembler as the parent, but for the right `sizeof`.
- -g, -gline: the storage and the lengths of `int h[5]; int h[];` are right now.
- 2,000 arrays declared three times: 0.10 s against 0.06 s in the parent, one run each.
- tbug451.c: output as the baseline, clean with clang -pedantic and the sanitizers. The
  local gcc warns about `&g + 1 == g + 3` (always true) only. MSVC was not run.
- Same root, old in both trees, without any redeclaration: `char g[]="hello"; sizeof *&g` is 1
  instead of 6 (`sizeof g` is right there).

# Re-check of F1s

HEAD 7f5c67eb against par bc7295db and clang. F1s is fixed, and so is `sizeof *&g` without a
redeclaration. No suite program gets worse code.

| Check | Result |
|---|---|
| 11 string forms x 16 declarations x 14 uses, one use per program (2,464) | every char string is right (1,776). The differences my script showed there were sums over 16 bits, a fault of the script |
| Every fifth or so of them with peep (493), 77 related programs (struct members, rows, bounds, enum, initializers, inline, lists) with and without peep | the char forms are right |
| Assembler of 1,498 programs (tests, benchmarks, scratch), without the version line | 243 refused by both. 7 differ: tests of this branch. Six of them the parent refuses; in tbug351.c only the corrected sizes differ |
| The same with -g and -gline | 9 more differ, each only in the last field of `;@dcc-global` lines: the length of the string instead of "0" |
| tbug451.c | agrees with the baseline, clean with clang -pedantic and the sanitizers |

Not blocking: wide strings are still wrong, which is the open BUG-306 (the address of the string is
stored in one element). The changed line does not touch them. BUG-449 changes how a typedef'd
local meets that bug:

| Program (in a function, `typedef wchar_t C[];`) | Change | Parent |
|---|---|---|
| `C g=L"hey"; N(g)`, also `{L"hey"}`, and static with braces | 1, should be 4 | refused (E0602 at `g[`); plain `sizeof g` is 1 |
| `static C g=L"hey";`, `static C g=L"";` | refused (E0906) | accepted; the element is wrong, but `sizeof g` of `L""` is right |
| the same without the typedef | wrong, or refused when static without braces | the same as the change |

By the letter the first row is "refused before, wrong now". I count it as BUG-306 because the
form without the typedef gives the same wrong result in both trees. A refusal of every wide string that initializes an
array would be safer until BUG-306 is fixed.
