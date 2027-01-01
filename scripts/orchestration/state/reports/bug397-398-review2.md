BLOCKING

# Second review of bind/b397: d193c4c3 against 710e615c

One blocking finding, B8. It comes from BUG-397 alone, now that BUG-332 is out.
BUG-398 and BUG-401 are clean apart from one size nit.

## B8 (BLOCKING): `**v = e` and `&**v` on a VLA of pointers with 2 or more dimensions

`fin2/g1.c`, same result with and without dccpeep:

```c
#include <stdio.h>
static int a, *pa = &a, *pb = &a;
static void f(int n)
{
    int **v[n][2];
    v[0][0] = &pb;
    **v = &pa;
    printf("%d\n", v[0][0] == &pa);
}
int main(void) { f(3); return 0; }
```

`fin2/g2.c`:

```c
#include <stdio.h>
typedef int (*F)(int);
static int a(int x) { return x; }
static int b(int x) { return x + 1; }
static void f(int n)
{
    F v[n][2];
    v[0][0] = a;
    **v = b;
    printf("%d\n", v[0][0](4));
}
int main(void) { f(3); return 0; }
```

| | branch | parent | clang |
|---|---|---|---|
| g1.c | **0** | 1 | 1 |
| g2.c | **10364** | 5 | 5 |

The store goes through a wild address, so some programs also crash.

**Cause.** In `T *v[n][2]`, `*v` is a row, so it is an address and must not be
loaded. A load is still emitted for it, and the rule that BUG-397 deletes from
`mir_infer_indirect_pointee_types()` happened to remove that load. In `T *v[n]`
the load is real, and there the deletion is right. BUG-332 gave the name its row
facts and hid this, so BUG-397 cannot land alone as written.
"Only VLAs reach the rule" still holds; "no VLA needs it" does not.

**Forms seen wrong** (elements `char *`, `int *`, `int **`, struct pointer,
function pointer; not every form fails with every element):

- `**v = e`, `*&**v = e`
- `&**v` as an argument or in address arithmetic, also with 3 dimensions
- `*(&*v)`, `*(i, v) + j`

**Programs right in the parent, wrong on the branch:** 10 in h1x, 5 of 234 in mp,
17 in mat/r1/r2, 7 of 5000 in r3.

**Possible repair, tried in a copy only.** Keep the deleted rule, but only when
the declared object has pointer elements and `mir.declared_dim_counts[i] > 1`,
placed before the `memory_flags & 256` test. Result:

- All the programs above are right again.
- The 39 mat/r1/r2 programs that BUG-397 repairs stay right.
- One program the branch repairs is wrong again, as in the parent:
  r3/r02746, `F v[4][3]; (*(i,(*v)))(5)`.

I did not run the repository's suite on it. It also looks the object up by name,
so shadowing (a 1-D and a 2-D `v` in one function) needs its own test.
The other way is to land BUG-397 together with BUG-332.

## BUG-397, the rest

- Wrong in the parent, right on the branch: 39 in mat/r1/r2, 26 by hand, 16 in r3.
- Both trees accept the same programs (mat, r1, r2, r3, g1, h1, h2), so nothing is
  newly rejected and nothing rejected before is now wrong.
- Fixed arrays of pointers (g1, 1500 programs): generated code is identical.
- Still wrong in both trees: 17 in mat/r1/r2, 9 by hand, 5 in r3, 16 in mp.
  Examples: `**v = **(v+1)`, `*(*v+1)`, `*(v[1]+1)`. This is open BUG-332.

## BUG-401: no way round the gate found

| set | programs | branch | parent |
|---|---|---|---|
| i1: 68 expressions x 17 body shapes | 1156 | all right | 325 wrong, 14 rejected |
| sg3: random, with `(f)` | 2500, 2487 ran | all right | 2307 rejected, 21 wrong |
| sg4: random, no extra parentheses | 1800, 1792 ran | 1791 right, see below | 294 wrong that the branch repairs |
| h5: by hand | 20 | all right | 3 wrong, 4 rejected |

- s4/s0784 is wrong in both trees only because it depends on unspecified argument
  order. Without that (`un/u1.c`) the branch is right.
- The i1 shapes cover return, void, early return, guard, pointer local, nested
  inline, byte predicate, bool, no arguments, long and char. h5 adds loop heads,
  VLA bounds, bit-fields, recursion, 10 nested levels, late definitions, macros.
- By reading: compound literals, va builtins and calls through anything but an
  identifier are declined already. `(c ? f(x) : g(x)).m`, `(0, f(x)).m`,
  `(b = f(x)).m` and struct arguments need no `#sret` and are right when inlined.
  `narrow_return_expr` is used only for bounds. The automatic byte and boolean
  shapes do not admit a member of a call.

**Size**, for programs right in both trees:

- i1: a body used once grows by about 10 instructions, plus the call time.
  A body used more often shrinks, by 100 to 1300 instructions.
- sg4: 654 programs, 336 grow and 318 shrink; in total 14294 fewer of 634292
  instructions. The largest growth is s0714, 661 to 1233. There the branch emits
  three more functions out of line (15 against 12, main included). I did not
  trace where the rest of the growth comes from.
- tests/*.c: only tcallpar, tinlsret and tvlaptr change.

**N7 (non-blocking, size only):** the gate also declines a member of a call
through a function pointer, `pf(x).y`. That form needs no `#sret`, and the parent
inlined it correctly (`fin2/pf.c`, all 17 i1 shapes). The gate could decline only
when the callee symbol is `SC_FUNC`, the test that
`ast_add_struct_return_member_temp()` uses.

## BUG-398 with inline functions: clean

Every newly accepted program in sg3, i1, h3, h3x, h5 and s1 is right. In s1, 728
are newly accepted and right; 471 are rejected by both trees because they use
`**a` on 2-D VLA rows (BUG-332).

## Compile time

`f(f(...).m).m` is exponential in both trees with equal times (0.20 s at 10
levels, over 40 s at 64). That is recorded as BUG-405; the branch makes it no
worse. The new gate adds one constant-time test for each member node.

## Z80 note

The surplus load in B8 is `ld a,(hl) / inc hl / ld h,(hl) / ld l,a`, 24 T and
4 bytes. No new shorter sequence to report this round.

## Limits

- BUG-400 was not tested again; round 1 found it clean.
- `check-compile-scaling.py` and the repository's suite were not run.
- Programs ran with and without dccpeep against clang with ASan and UBSan. Some
  large sets were first compared by generated code (`cmp.py`), and only the
  programs whose code differs were run.
