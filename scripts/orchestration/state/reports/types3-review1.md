BLOCKING

# Review: rows of an AstNode derived from `ctype` (db5b5135 against bc7295db)

Three defects, all silent (no diagnostic for the basic use). The reproducers
give a wrong result with and without the peephole pass.

## Blocking

### A. A pointer to an array whose bound uses `offsetof` loses its rows

```c
struct s { int8_t a[3]; int8_t b; };
int16_t a[4][3] = {{1,2,3},{4,5,6},{7,8,9},{10,11,12}};
int16_t (*p)[offsetof(struct s, b)] = a;
printf("%d %d\n", p[1][0], (int)(sizeof p[0] / 2));
```

clang `4 3`, parent `4 3`, change **`2 1`**.

- `p + 1` steps 2 bytes, `&p[2] - p` is 6, `p[1][1]++` writes the wrong
  element. `**(p + 2)` and `(*(p + 1))[0]` are now rejected (E1002).
- Globals, locals, static locals and parameters. Of 28 probes the change got 17
  wrong and refused 3 that the parent compiled right.
- Cause: `ct_read_suffixes` (dcc_ctype.c, about 389) asks
  `array_dim_has_runtime_identifier` (dcc_expr.c:531, test about 569), which
  calls every identifier that is not an enum constant "run time", so also
  `__offsetof`. The table gets count -1. The symbol's dims were right and the
  parent used them; `ast_row_bind_ident` (dcc_ast.c, about 308) now reads only
  the table.
- Skipping `__offsetof` in that test made all these probes right (scratch copy).
- Bounds that work: enum, `sizeof`, cast, `?:`, `3L`, `0x3`.

### B. Local, static local or parameter that points to an array of a typedef'd pointer to array: one load is missing

```c
typedef int16_t (*Fp)(int16_t);
typedef Fp (*FR)[2];
Fp fa[2] = {f1, f2};                  /* x * 7, x * 14 */
FR fr[3] = {&fa, &fa, &fa};
int16_t par(FR (*p)[3]) { return (*p)[1][0][1](4); }
int main(void) { FR (*l)[3] = &fr; printf("%d ", (**l)[0][1](4)); printf("%d\n", par(&fr)); return 0; }
```

clang and parent `56 56`; change **prints nothing** (calls a wrong address).

Same defect, refused by the parent (E1002) and now wrong:

```c
typedef int16_t *(*R)[2];
int16_t x[3] = {5, 6, 7}; int16_t *t[2] = {x, x + 1}; R r[3] = {&t, &t, &t};
int main(void) { R (*l)[3] = &r; printf("%d\n", (**l)[0][1][0]); return 0; }
```

clang `6`, change **3072** (garbage).

- Also `static FR (*l)[3]`, `static inline` functions, `R (*l)[2][3]`, and a
  K&R parameter. Right: globals, members, function results, `R l[3]`,
  `R p[][3]`, and the type written without the typedef.
- Cause: the symbol has dims `3 2` (the typedef's row is appended), the table
  says pointer to array 3 of pointer to array 2. `DCC_CTYPE_AUDIT=1` reports
  this `CTYPE differs`. The AST now has the right rows, but dcc_mir.c (about
  3060-3260: `mir_pointer_array_root`, `mir_pointer_array_dim_count`,
  `mir_index_result_is_array`) still reads the symbol's dims, takes `**l` for
  a row and drops its load.
- File scope corrects the dims with `ct_find_row` (dcc_func.c:4117-4125). Not
  done at: dcc_declarator.c about 482-492 (local) and 595-611 (static local),
  dcc_func.c about 2433 (prototype) and 2329 (K&R).
- The same correction at the first three sites fixed every such probe (scratch
  copy; K&R site not patched). Caution: my version then refused
  `(&0[&(&(*l1)[1])[zero]])[zero]` with `uint16_t (*l1)[]`, which the change
  compiles right, so leave arrays of unknown length out.
- Running the audit over the tests could not find this: no test has the shape.

### C. `sizeof` of an element behind an array of pointers to arrays of unknown length

```c
uint8_t x[3] = {1, 2, 3};
uint8_t (*u[2])[] = {&x, &x};
printf("%d\n", (int)sizeof (*u[1])[1]);
```

clang and parent `1`, change **`2`** (the size of a pointer).

- Also `sizeof **u[0]`, a local `u`, and elements of `int32_t` (2, not 4) or a
  6-byte struct (2, not 6). A struct member `m.q[1]` is right.
- With a known length (`uint8_t (*k[2])[3]`) both trees give 2: that is open
  BUG-351. The change extends it to the unknown-length form.
- Cause, by reading only: these rows are now known, so the AST builder rewrites
  the access to `u[1][0][1]` (`ast_row_subscript`), and the `AST_INDEX` case of
  `ast_sizeof_expr_value` (dcc_ast_build.c, about 612) returns the size of an
  element of `u` even when there are more subscripts than `u` has dimensions.
  Limiting that case to `index_count <= s->dim_count` is the likely fix, and may
  fix BUG-351 too; not tried.

## Non-blocking

- "All output identical except BUG-431/432" is true for the 1002 programs in
  tests/ (plain, `-g`, `-gline`; only trowunk differs), not in general. A few
  generated programs are right in both trees with different code (for example
  with `struct st **(*g)[]`, where the new code is shorter), and over 300 of
  6000 are now right that the parent refused or got wrong (unknown-length rows
  through comma, `?:`, members, calls). The commit text could say so.
- `mir_clone_inline_expr` (dcc_mir.c, about 2137) compares only `ctype`, so an
  array argument for a `p[][3]` parameter now gets a cast. No failure found.
- tests/trowunk.c: expected values checked by hand; no undefined behaviour or
  MSVC/GCC 11 problem seen by reading (not compiled with either). Add an
  `offsetof` bound, the two programs of B and the one of C.
- CHANGELOG.md and compiler-bugs.md (BUG-431, 432, 433): texts are right.

## Old bugs (wrong in both trees)

Searched for in compiler-bugs.md; only 2 is related to a known entry.

1. `?:` with `(void *)0` loses the step. `int16_t m[3][1] = {{1},{2},{3}}, x[3] = {5,6,7}, z = 0;`
   `(z ? (void *)0 : m)[2][0]` gives 2 (3); `*((z ? (void *)0 : x) + 1)` gives
   0 (6). Rows of one struct are wrong too; `uint32_t` `[1]` is refused.
2. `int16_t (*a[2])[2] = {&x, &x}; int16_t v[two]; v[0] = 1;` then `(*a[1])[0]`
   gives 0 (7). The array is taken for a VLA and gets a 2-byte slot, so its
   second element overwrites the saved IX. A silent form of open BUG-357, which
   records only the internal error.
3. `Fp *fb[2] = {fa, fa}; Fp *(*g[2])[2] = {&fb, &fb};` `(*(*1[g])[1][0])(4)`
   calls a wrong address; `g[1]` is right.
4. Member with five dimensions, `int16_t a[2][2][2][2][3]`: `sizeof s.a[1]` is
   16 (48), `*s.a + 1` is garbage, element access is refused.
5. `FR (*q)[3] = gp; return q[0][2][0][1](4);` is wrong in both; same cause as
   B, and the fix for B fixes it.
6. `sizeof *&"abc"` is 2 (4). `sizeof *(c ? un : &x)` with `int16_t (*un)[]`
   and `int16_t x[3]` counts one element (3): no composite type.

## Z80 code that could be smaller or faster

- `pm[i][3]`, `(*(m + i))[2]`: the constant is added at run time
  (`ld de,_m / add hl,de / ld de,4 / add hl,de`); use `ld de,_m+4`.
- `p[1][2]` of a parameter: two additions (8, then 4); use one `ld de,12`.
- `int (*l)[4] = m;` set once: stored to and reloaded from (ix-2). Propagate
  the address and drop the frame: `ld hl,(_m+2)`.
- `++p` of a parameter used once goes through (ix+4)/(ix+5); add to HL.
- VLA setup stores the size and SP in slots and reloads them at once.

## Covered

- Whole src diff and all readers of `ctype` and `ast_row_*`.
- 6000 typed random programs against clang and the parent (3000 peep, 3000
  nopeep): structs, members, typedefs, qualifiers, function pointers, calls,
  inline functions, parameters, conditionals, comma, initializers, VLAs. The
  failures left after trial fixes for A and B are C or old bugs. The comparison
  is per program, so a parent refusal elsewhere in the file can hide a
  regression; C was found that way, by splitting one up.
- Targeted probes for the other listed topics, including strings, compound
  literals, `extern` arrays completed later, run-time rows and `sizeof`.
- Compile time: 4000 distinct array types 0.029 s (parent 0.033), 500 row
  terms in one expression 0.110 s (parent 0.107). No table limit reached and no
  quadratic growth seen.
- Scratch was /home/dave/GitHub/dcc/rev3, not /tmp/rev3 (my instructions forbid
  /tmp); it is deleted. Nothing in the trees was changed.
