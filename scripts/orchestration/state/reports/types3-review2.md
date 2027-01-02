BLOCKING

# Second review of bc7295db..b0460115 (rows from the type table)

Four defects (D, F, G, H). All were run on l3 at b0460115, on par and with clang; each access was compiled alone. G and H also fail with the optimizer off.
"ok" = same as clang, "refused" = compile error. `struct s { int8_t a[3]; int8_t b; };`

## D. A local array of a typedef with an offsetof bound loses the typedef (new with the fix of A)

    typedef int16_t T[3];
    typedef int32_t (*Q)(int32_t, int8_t);   /* q(a,b) = a*3+b */

| Program (locals) | parent | change | clang |
|---|---|---|---|
| `T v[offsetof(struct s,b)]; sizeof v[1]` | 6 | 2 | 6 |
| same, `(char*)&v[2] - (char*)v` | 12 | 4 | 12 |
| same, `v[1][2] = 6;` | ok | refused E1002 | ok |
| `static T v[offsetof(struct s,b)]; sizeof v` | refused | 6 | 18 |
| `Q v[offsetof(struct s,b)]; v[1]=q; v[1](5,2)` | 17 | 393190 | 17 |

Cause: the bound is now evaluated. `parse_offsetof_value` (dcc_symbols.c, about 1216) calls `parse_type_name_decl`, which overwrites the `g_typedef_*` globals of the declaration being parsed. The parent took the array for a VLA and skipped the tokens.
Fix tried: `typedef_parse_save`/`typedef_parse_restore` around it; all cases above became right. Better: around the bound in `parse_array_declarator_dims` (dcc_expr.c, about 650), which also cures the old bug with casts (below).

## F. sizeof an element behind a compound literal (from the `index_count <= dim_count` limit)

dcc_ast_build.c, about 608. `int8_t *t[3]; typedef int8_t *(*R)[3];`

| Expression | parent | change | right |
|---|---|---|---|
| `sizeof ((int8_t **[2]){t,t})[1][0]` | 2 | 1 | 2 |
| `sizeof ((R[2]){&t,&t})[1][0][0]` | 2 | 1 | 2 |

The uint8_t form fails too. The limit also covers `AST_COMPOUND_LITERAL`, and the calculation that now takes over has lost a pointer level. Named objects are right.

## G. Typedef'd pointer to an array typedef whose elements are two or more pointer levels deep

    typedef int16_t **B[3]; typedef B *Q;   B b = {&xp,&yp,&xp};
    int16_t f(void) { Q v = &b; return **(*v)[1]; }     /* 6 */

Parent 6, change 1732. `***v[0]` and `****v` are garbage too. Elements that are typedef'd pointers to arrays (of pointers), `T **` or function-pointer rows all fail; a member `Q q` also fails (random seeds 2039, 2116, 1205).
Right: `B *v`, parameters, and elements with one level.
Cause: the type code stops at two levels, so dcc_func.c, about 3684 (`array_base_type == type`), records the typedef as an array. This is an old fault (par and l3 both refuse `static Q v = &b;` and `Q v; v = &b;`), but the parent read such a local correctly.
Fix tried: before that line, if `ctype` is a pointer to an array and `array_base_type == type`, set `typedef_dim_count = 0`. This cures every G case, and the refusals as well.

## H. Pointer to an array of unknown length of a typedef'd pointer to an array of pointers

    typedef int16_t *(*R)[2]; R ra[2] = {&i,&i};
    int16_t f(R (*p)[]) { return *(*(*p)[1])[1]; }      /* f(&ra): parent refused, change garbage */

    typedef Fp (*V)[];                                   /* Fp: function pointer */
    int16_t g(V (*p)[]) { return (*(*p)[1])[1](4); }    /* parent right, change crashes */

Local, static local, parameter, K&R parameter and block-scope `extern`; the inline form fails for Fp. Also through `typedef R (*Q)[]; Q v`. File-scope objects and members are right.
One load is missing in the code. Cause: `ct_drop_typedef_row` (dcc_ctype.c:253) does nothing when a bound is unknown, so the row of R stays appended.
Fix tried: in that case set `g_ptr_array_dim_count = 0`. This cures every H case.

**Related, not cured by that:** `typedef R *Q; Q (*v)[2]` and, as parameters, `R *(*v)[2]` and `R *(*v)[]`. Here the typedef is not directly a pointer to an array, or the declarator adds a `*`. With rows `[1][2]` or `[]` the parent refuses and the change reads wrongly; with row `[2]` both are wrong. Taking the rows from the table whenever it has a type for the declarator would probably cover all of them.

## Programs the parent refuses that now compile wrongly

- `static T v[offsetof(struct s,b)]` (D).
- `R (*p)[]`, and `Q p` with `typedef R (*Q)[]` (H), R a pointer to `[2]` or `[1][2]` of `int16_t *`, `int16_t **`, `S *` or function pointers.
- `A *v` and `Q v` with `typedef R A[2]; typedef A *Q`, R a pointer to an array of unknown length of pointers (G family).
- `typedef R *Q; Q (*v)[2]`, and parameter `R *(*v)[2]`, rows `[1][2]` or `[]`.

Matrix (7 element types x 3 rows x 15 declarators x 12 places = 3780 programs), change/parent: WRONG/ok 58, WRONG/refused 188, ok/WRONG 665, ok/refused 978. With the trial fixes for D, G and H: WRONG/ok 0, WRONG/refused 46 (only the "related" forms), and no new failure. I did not run the regression suite on the trial fixes.
A gate test could hold one line per row of the tables above.

## Non-blocking

- Block-scope `extern` of some typedefs of unknown-length function-pointer arrays is now refused (seeds 1416, 2014). The parent was mostly wrong there.
- Random programs refused by the parent and now wrong through the old literal bug below: seeds 1819, 1838, 1857, 2313. 1477 is probably the same; I did not reduce it.

## Old bugs (both trees)

- A cast in the bound of a local array has defect D: `T v[(int16_t)3]` gives `sizeof v[1]` 2; `Q v[(int16_t)3]` calls wrongly.
- `*` of a compound literal with three dimensions: `const int8_t (*p)[3] = *((const int8_t[1][2][3]){...}); p[1][2]` reads 32, not 71.
- `static Fp v[1][1]={{f1}}; (*(*&0[v]))(4)` crashes; with `[1][2]` it is right. Perhaps BUG-435.
- `sizeof ((I[2]){g,g+1})[1]`, with I a pointer to a row, is wrong.
- sizeof with a reversed subscript on an array of pointers or a VLA is wrong.
- `int (*(*v)[2])[2]` is refused.

## Tests and texts

- trowtdp.c and tbug351.c: no undefined behaviour (gcc 15 with ASan and UBSan), no warning with `-std=gnu11 -pedantic -Wall`, output equals the baselines. By reading they are valid for GCC 11 and MSVC; neither was available to run.
- CHANGELOG.md:178 and the BUG-440 line in compiler-bugs.md are true for known lengths, not for `R (*p)[]` (H).
- An untracked `out.mac` (14:25:24, the default name of dcc's output) is in ~/dcc-wt/l3. It is not from my programs; I left it.

## Covered

- The fix commit: `array_dim_has_runtime_identifier` with its callers, `ct_drop_typedef_row` with its four callers, the sizeof limit.
- Typed random programs: seeds 0-179 on l3; 1000-2499 (about 37000 accesses) on l3 plus the trial fix for D, so that D did not hide other faults. 19 kinds of declarator, sizeof of sub-expressions, offsetof and other constant bounds, peep and nopeep.
- The matrix above and about 150 hand-written accesses.
- Limits: rows of run-time length are mostly refused by both trees, so they were hardly tested. No new Z80 ideas in this round.
