# Landing 3: rows come from the type table

Change: `AstNode.row_type`, `row_dims`, `row_ndims` and `row_object` are gone. `ast_row()` in dcc_ast.c walks `ctype`.
Every node that designates an array, or points to one, now has its `ctype`. `ast_table_type(n)` is the older meaning of
the field: 0 for a plain array that the type table does not keep. `end_line` no longer shares its place. A node is 184
bytes (208 before).

Conventions
- An object of run-time length has an array type with count -1 and behaves as a pointer to its first row.
- Count 0 is an unknown length. It is allowed for the outermost bound only; any other odd bound gives no row.
- A kept array symbol with count 0 takes the bound that its initializer found (`s->dims[0]`).
- The inline argument cast is left out only if the types are equal. Comparing decayed types lost `;@dcc-loc` records.

Bugs
- BUG-431 fixed: `int (*p)[]` stepped as a plain pointer. BUG-432 fixed: `&p` of a parameter `int p[][3]` lost its rows.
- BUG-433 recorded, not fixed: the rows of a parameter `void *p[][3]` are 3 bytes long, not 6 (`ast_symbol_row`).

Proof
- Suite, probes and 33,769 older probe files: the output is identical in five modes, except the new test `trowunk`.
- 35,000 random row programs (repro-s6/rows3): none newly refused or wrong. Of those that differ and are valid, 377 were
  wrong and 1006 were refused before; all are right now.
- Fuzz windows, sanitizers (6276 compiles), scaling (twice) and prepush pass. Coverage 97.7%, 511 events, dead code 2.

## After the reviews

Rows that the older fields lost, now right (each refused or wrong in the parent unless noted)
- BUG-351: `sizeof t[1][0]` of an array of pointers. BUG-440: `R (*p)[3]` and `R (*p)[]`, R a typedef'd pointer to an array.
- BUG-442: a cast, `sizeof` or `offsetof` in an array bound replaced the typedef of the declaration. Cured for all of them
  by saving the declaration around the bound (`parse_typed_array_bound_expr`).
- BUG-443: `typedef B *Q`, B an array of `T **`, was taken for an array.
- Pointers at file scope to arrays of unknown length of a typedef.

- BUG-449: a local of a typedef'd array without a length, `typedef int V[]; V v = { 1, 2 };`. Found with the matrix; fixed
  here because the cure of BUG-443 turned 8 refused programs of its family into wrong ones.

- BUG-451: `T a[];` after a declaration with a length took the length away, and `int a[5]; int a[];` reserved no storage.
  The cure of BUG-449 turned a refused form of it into a wrong one. `declared_array_length()` gives the known length, and a
  string literal now stores the length that it infers in `dims[0]` too.

Reviews: `types3-review1.md` (3 blocking faults), `types3-review2.md` (4: D, F, G, H), `types3-review3.md` (E1 to E8),
`types3-review4.md` (F1, F1s = BUG-451; then clean but for wide strings, BUG-306). All the blocking faults were new ways to lose or double a row in the older fields when the
declaration has a typedef. After the third review they were fixed at one cause instead of case by case: `ct_settle_row`
decides the rows of every declared object (local, static, parameter, file scope) from the type table, the dimensions of a
typedef come from the table too, and a declaration saves all its state around a nested one (`declarator_parse_save`).

Lesson: hand-written cases missed all of them. `repro-s6/types/mx.py` builds the whole matrix (elements x rows x
declarators x places, 36774 programs) and compares two trees with clang; run it for every change of declarators or rows.
`NTH=7 OFF=k python3 mx.py l3n par` takes 3 minutes, the whole 20. Result at the end: nothing worse than the parent.

Open, recorded: BUG-433 to 438, 444 to 446 (445 is fixed by landing 6; 441 is kept for landing 7).
