NON-BLOCKING ONLY

Review of ea1105c1 "Size sizeof operands from the type table (BUG-390, BUG-439, BUG-445)" (`~/dcc-wt/l6`) against its parent 8a6e6657 (`~/dcc-wt/l3`) and clang 21.
No program was found that is right in the parent and wrong or refused in the change, and none that the parent refuses and the change compiles wrongly.

## Faults of the change (none blocking)

### 1. Nested grouped type names of unknown size take exponential time

```c
/* n levels of sizeof(char (*[])[ ... ]) around 2 */
unsigned x = sizeof(char(*[])[sizeof(char(*[])[ /* ... */ 2 ])]);
```

| Levels | 14 | 16 | 18 | 20 | 22 | 24 |
|---|---|---|---|---|---|---|
| change | 0.08 s | 0.30 s | 1.15 s | 3.5-4.6 s | 18 s | > 40 s |
| parent | 0.02 s | 0.01 s | 0.01 s | 0.01 s | 0.01 s | 0.01 s |

Time doubles per level. clang refuses the program (sizeof of an incomplete type), so valid code is not hit. The same happens where the nested size overflows 16 bits: `sizeof(char(*[ ... 2 ... ])[3])` doubles its size at each level, and 199 levels exceed 40 s (parent 0.01 s).

Cause: at its end `ct_grouped_name_size` (dcc_ctype.c) leaves the lexer behind the name only if `ct_size(type) > 0`. If the size is unknown, it goes back to the start and the caller reads the name again, once per level. Probable remedy (not tried): when `reading` is set and the name ends at `)`, keep the end whatever the size is, and give the old fallback size.

### 2. Valid nesting grows about with the cube of the depth

`sizeof(char(*[ ... 2 ... /2])[3])`: 50 levels 0.02 s, 100 levels 0.15 s, 199 levels 1.1 s; the parent needs 0.01 s. At 300 levels both refuse it (DCC-E0401), the change after 3.7 s and the parent after 0.16 s. No real program nests like this. Each level also copies all of `struct_defs`. `ct_grouped_name_size` restarts `ct_depth` at 0, so CT_MAX_DEPTH does not limit this nesting; another limit stops it. No stack overflow was seen; 2000 levels ran into the 60 s limit under the sanitizers.

### 3. `field_defs_same` still compares four dimensions (latent)

dcc_types.c:739 has `for (i = 0; i < 4; ++i)` over `FieldDef.dims`, which now holds 12. `merge_local_anon_struct` could therefore merge two passes of a local anonymous struct that differ only from the fifth dimension on, with equal total size. Four hand-written programs (widths from hidden enumerators, hidden variables and local typedefs, in loops and inline functions) did not trigger it. The bound should be MAX_ARRAY_DIMS, or the dim_count that is already known to be equal.

### 4. Tests and texts

- tests/tsizety.c, `deep`: `((int8_t *)&ff)[69]` reads a byte that is 0. The 7 was stored in `c[1][0][1][1][0][2]`, which is byte 68, so the check does not test the layout. Index 68 would print 7.
- CHANGELOG "`sizeof(char (*[3])[7])` and other grouped type names give the size of the whole array": names grouped twice are still refused, as in the parent: `sizeof(char (*(*)[3])[7])`, `sizeof(char (*(*[2])(void))[3])`, `sizeof(int (([2])[3])[4])`. compiler-bugs.md lists BUG-446 for the declaration only, not for the type name.
- BUG-445 is removed, but close relatives still have the wrong size in both trees (see old faults 1 and 2). BUG-447 and BUG-448 cover only part of them.
- Otherwise the three tests are fine: output equals the baselines with clang `-std=c11 -fsanitize=undefined` and with GCC 15 `-std=c11 -Wall -Wextra -pedantic` (only -Wsizeof-array-argument, which is intended). No object is changed and read in one argument list. GCC 11 and MSVC were not available; by reading, nothing in them should trouble either.

### Repaired by the change, not mentioned

`parse_global_compound_literal_address` copied up to 12 dimensions into `FieldDef.dims[4]` in the parent, an overflow in the compiler. The array now has 12.

## Old faults, the same in both trees

Sizes for a 16-bit target; "want" is clang.

1. Arithmetic or `&` on a compound literal: `sizeof((&(int[3]){1})[0])` 2, want 6; `sizeof(*((int[2][3]){{1}}+1))` 2, want 6; with `typedef char (*I)[3]`, `sizeof(*((I){g}+1))` 1, want 3; `sizeof((float[3]){1}+1)` 4, want 2.
2. `?:` and comma: `sizeof(*(1?(I){g}:(I){g}))` 1, want 3; `sizeof((char[4]){"abc"},(char[4]){"abc"})` 1, want 2.
3. Literal of an open typedef'd array: `typedef char Ca[]; sizeof((Ca){"hello"})` 1, want 6; `typedef int Iu[]; sizeof((Iu){1,2,3,4})` 2, want 8.
4. Strings: `sizeof(L"abc"[1])` and `sizeof(*L"abc")` 1, want 2; `sizeof(*&"abc")` 2, want 4.
5. Refused (E0920): `int f(void){ int *z; z = (int[3]){1,2,3}; return z[1]; }`. As an initializer it works.
6. Refused (E1002): `int f(void){ return ((int[2][2]){{1,2},{3,4}})[1][1]; }`.
7. Refused (E1002): `typedef int (*P)[3]; int g[2][3]; int f(void){ return (P){g+1} - g; }`.
8. Exponential time: `struct S{struct S*n;int a[3][4];}; sizeof(p->n->n ... ->a[1])`: 24 `->n` 0.4 s, 50 more than 40 s. It looks related to BUG-405.
9. `sizeof(p[two()])` with `p[][n]` does not call `two()`; C99 evaluates an operand of variable length type.
10. VLA type names (`sizeof(int[n])`, `int (*q)[n]` as a parameter), flexible array members in some uses and file-scope `const wchar_t ws[] = L"..."` are refused.

## Covered

- sizeof, each result compared with `clang --target=avr` (16-bit int and pointers):
  - about 500 expressions over globals, and 318 more over members, calls, casts, `?:`, comma, assignment, strings and reversed subscripts; type names, compound literals, locals, hidden names and parameters;
  - in returns, file-scope and static initializers, local and file-scope array bounds, enumerators, member bounds, typedefs, inline functions, nested sizeof and grouped names.
  - A random generator (typedefs, structs, members to 10 dimensions, parameters, nested blocks, type names): 2800 seeds, about 106,000 expressions, each in 2 to 4 contexts. No regression and no newly accepted wrong size.
- Members of 5 to 12 dimensions at run time: 400 random programs (full, partial and designated initializers; global, static, local and const objects; arrays of structs; indexing, `&`, pointer steps, memmove, assignment, structs by value; elements int8/16/32, float, char, pointer and struct). All the same as clang, with the peephole optimizer. 12 dimensions work; 13 are refused in both trees.
- Code through compound literals: 900 random programs give identical assembly in both trees, and 150 of them ran the same as clang. 308 forms with typedef'd arrays and row pointers differ only in four sizes that the change corrects. The repository corpus (tests, diagnostics, known-bugs) differs only in the tests of this commit.
- VLAs, extern arrays completed later, case labels and hidden typedefs: two hand-written programs, with and without the peephole optimizer. The only difference from clang is old fault 9. `case sizeof(char (*[4])[3]) / sizeof(char *) + 20` is right now and was wrong in the parent.
- Compiler under ASan and UBSan: the corpus, 3000 mutated sources, 150 random sizeof programs, 80 deep-member programs and the limit cases. No report.
- Cost per operand: 4000 grouped names, 2000 member operands, and chains of 180 `[i]` and nested literals and of 100 `*&` take the same time as in the parent, apart from faults 1 and 2.

Not covered: bit-field structs against the avr oracle (its layout differs), scripts/prepush.py, and hosts other than aarch64 Linux.

## Ideas for the Z80 code

Seen in `p->c[i][0][i][1][0][2]` and `p->c[1][0][i][1][1][0]` of `int8_t c[2][2][2][2][2][3]`:

- `ld de,6; add hl,de; inc hl; inc hl` should be one constant, `ld de,8; add hl,de`. Two bytes and 12 T-states less, and more when three `inc hl` follow. The constant offsets of several subscripts are not summed before selection.
- The constant 48 of an outer subscript is added before the variable part and 6 + 3 after it. Folding all three to 57 saves one `ld de,n; add hl,de` and the three `inc hl`.
- The same variable in two subscripts is scaled twice (`i*48 + i*12`); `i*60` needs one chain and no push/pop.
- Neighbouring parameters are each fetched with `ld hl,n; add hl,sp`. After the first one HL is one `inc hl` away from the second.
