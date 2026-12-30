# Type representation: design

Written on main c34d8f3a. It is the first step of `execute-type-representation.md`.

**Decision: a table of derived types. Declarations and AST nodes hold an index into it beside the integer of today, and the integer becomes
a value computed from the table.** The back end keeps reading the integer. The first landing changes no output.

## How a type is held today

A type is an `int`: base kind in bits 0 to 3, pointer in bit 4, unsigned in bit 5, second pointer level in bit 6, struct in bit 7, struct number
in bits 8 to 15. `type_add_ptr` on two levels returns the same type, so a third level is lost without a word.

What the integer cannot say is spread over other places, each with its own rules:

| Place | Holds | Cannot say |
|---|---|---|
| `Sym` | is_array, dims, elem_size, pointee_dims, pointee_elem_size, runtime_stride_name, proto_*, funcptr_* | a row behind the element of an array, a row in a static local |
| `FieldDef` | elem_type, elem_size, dims (4 only) | a pointer to a row |
| `TypeDef` | array_len, dims (12), proto_*, is_func | a pointer to an array |
| `AstNode` | row_type, row_ndims, row_object, row_dims | a pointer to a pointer to a row, a function type |
| parser globals | g_typedef_array_*, g_ptr_array_*, g_last_array_*, current_field_array_elem_size, g_funcptr_* | whose they are: any nested parameter list, cast or `sizeof` overwrites them |

The last row is why the fixes of BUG-368 and BUG-369 failed two reviews: a declarator reads what an earlier one left in a global.

## The count

Lines that read the integer directly, by pattern search, so to be taken as sizes and not as exact numbers:

| | test bits with a mask | compare a type with == or != |
|---|---:|---:|
| back end (`dcc_mir*`) | 1469 | up to 974 (the pattern also finds comparisons that are not of types) |
| front end | 208 | 25 |

About 240 uses of the parser globals for shape, and 983 lines that name dims, elem_size or row_*, 605 of them in the front end.

## The choices

1. **More fields beside the integer.** Rejected. BUG-316 to BUG-371 come from this: each new field needs a rule in each of the places above.
2. **The table index in the free upper bits of the integer.** It would pass through every function that takes an `int type`. Rejected: every ==
   in the back end would have to drop the upper bits, and one that is missed turns a kernel off or on without an error.
3. **The table index in a field of its own.** Chosen. The back end sees the integer as before. A forgotten place keeps today's behaviour.

## The table

    struct CType { int kind; int target; int count; int proto; int code; int size; int next; };

- `kind`: scalar, struct, pointer, array, function. `target` is the type pointed to, the element, or the result.
- `count`: bound of an array, 0 if not known, -1 for a run-time bound. The run-time stride itself stays in `Sym`.
- `code`: the integer of today. A pointer of three levels or more gives two, as now. An array gives the code of its scalar element.
- `size`: computed on demand for a struct, because a struct can be completed later.
- One entry per distinct type. Two types are the same if their numbers are equal. Lookup is a hash over kind, target, count and proto with
  chains (`next`), and the table and its buckets grow together, so the cost does not depend on the size of the program.
- Look-aheads parse the same text again. They find the same entries, so nothing has to be undone. No number is ever printed.
- Volatile, const and register stay where they are. They are not part of the bugs, and adding them would double the first step.

Main operations: `ct_pointer(t)`, `ct_array(t, n)`, `ct_function(result, proto)`, `ct_target(t)`, `ct_decay(t)`, `ct_code(t)`, `ct_size(t)`,
`ct_step(t)` (what `p + 1` adds). `AstNode` loses row_type, row_ndims, row_object and row_dims (30 bytes) and gets one int.

## The landings

Each lands alone, with all checks of the workflow.

1. **Table, and BUG-381.** Every declaration gets its number from the declarator that is parsed, beside the old fields. A check behind an
   environment variable compares code, size, dims and step of the number with the old fields for each symbol, parameter, member, typedef and
   function result, over the whole corpus. AST nodes are left to landing 3, where they get the number. The declarator is read a second time for
   this, only under `DCC_CTYPE_AUDIT`; ordinary compiles use the table for the base type alone. Where they differ, an old field is wrong (a known bug) or the table is. Output byte-identical except for BUG-381.
2. **File-scope declarations: BUG-368, 369, 370, 366.** A declarator starts from the number in `DeclBase`, a value and not a global, so nothing a
   parameter list does can reach the next declarator. Tests of the parked branch: tgdeclst, tfpdecl. The error for a type that the back end cannot
   handle goes on the use, not on the declaration.
3. **AST nodes: row_* replaced by the number.** Byte-identical.
4. **Steps over rows: BUG-277, 367, 371.** `p + 1`, `p += k`, `p - q` and `p[i]` ask `ct_step`. This is the 32-bit step that Dave requires.
5. **Pointer levels: BUG-322, 323, 337, 316.** The result of `*` and `[]` is `ct_target`, so a third level comes back when it is reached.
6. **sizeof: BUG-318, 328, 351, 355.** `sizeof` asks `ct_size`. Much of `dcc_ast_sizeof.c` (945 lines) should go.
7. **Function types: BUG-317, 330.** The prototype comes from the type of the callee.
8. **Delete** the parser globals and the shape fields that nobody reads any more.

BUG-316 and BUG-317 may have a cause of their own in the lowering of `*`; landing 5 or 7 will show it. BUG-323 was not on the list of the prompt
and belongs to it.

## Landing 2 as built

Two versions were BLOCKED in review (`types2.md`). The third is split: 2a, the declaration lists (`types2a.md`), and 2b, the rows of
expressions (`types2b.md`).

The first version did without the table: a typedef says which type its dimensions belong to (`array_base_type`), and "one pointer above that
type" was the test for a row. Its review found valid programs that lost the row behind two pointers, so the second version uses the table.

- `Sym.ctype`, `FieldDef.ctype` and `AstNode.ctype` hold the entry, but only if an array lies behind a pointer or a function (`ct_has_row`).
  All other types keep 0 and the old rules, which is why ordinary programs compile to the same code.
- `ast_row_bind_type` derives the row of a node from its entry; `*`, `[]`, `&`, a call, a cast, `+`, `?:` and `=` pass the entry on.
- The declarator is read a second time only if the base type names an array or something is grouped (`ct_declarator_if_needed`).
- `parse_global_row_address` folds an address constant from the expression if it goes through a row; the token parsers do the rest.
- The clone of an inlined body copies the rows, and an argument with other rows than its parameter gets a cast.
- The temporary of an inlined argument has the rows of its parameter (`mir_give_temp_rows`), and MIR asks the table for the type of an
  element or of `*p` before it takes a level off the type code (`mir_table_type`).
- A row whose elements are pointers to rows (`Rp (*v)[2]`) gets its dimensions from the table in every scope (`ct_find_row`). The
  dimensions of the typedef belong to the row behind.

This brought forward BUG-277, 280, 284, 299, 328, 337, 355, 356, 367 and 371. BUG-366 stays open: `Fn *t[]` needs BUG-317 first.

## Better Z80 code with every repair

Required by Dave: each repair also improves the emitted Z80 code where it can. Read the code of the test programs and of every function whose
output changed. An improvement gets its own commit and test, and lowers the performance rows. Next to a byte-identical landing (3) it is a
landing of its own. The report of each landing says what was found and what was done.

| Found | Places | State |
|---|---|---|
| Two byte constants joined into one pair constant; `ld hl,(X)` + `ld a,l` to `ld a,(X)`; byte loads through HL from a static address to `ld de,(X)` | 174 programs faster, 11 smaller | built on branch `z80-combine`, lands after 2b |
| A global kept in BC across what does not read BC | - | landed with BUG-387 |
| `ld de,(_n)`, `ld b,e`, `ld a,b`, `or a` before a shift by a variable | 133 | open |
| `ld c,l` whose result nobody reads | not counted | open |
| `ld a,0` to `xor a` where no flag is read afterwards | about 130 | built on `z80-combine` |
| A 32-bit load through HL read its low word over the stack (96 cycles, now 54) | 1,191 in 159 programs | built on `z80-combine`: 194 programs faster, up to 6.6%, 38 smaller |
| The difference of two addresses in the same object is computed at run time | 19 in 7 programs | open, low value |
| `push ix`, `pop hl`, `ld de,n`, `add hl,de` for the address of a local | 4637 | no better sequence found yet |

## Left for later landings

- `ct_hash` gives array(t, c) and array(t + 1, c - 31) the same hash. No slowdown seen; mix better when the table gets busy.
- Landing 7: parameters after the 16th are dropped, so different function types can share a number.
- Rows with a run-time size keep the old rules (BUG-332).

## Where it can go wrong

| Risk | Answer |
|---|---|
| A program that is an error today compiles and is wrong | the review rule: turn it back into a clear error until its landing |
| A kernel in the back end depends on a wrong type | landings 1 and 3 are byte-identical; each later one lists the functions that lose a kernel |
| A node without a number (built by the inliner or a rewrite) | the number is 0 and the old rule applies; the check counts these, and the count must be 0 before landing 8 |
| Compile time | one hash lookup per declarator and per pointer or index node; `check-compile-scaling.py` before and after each landing |

## Found while counting

BUG-381: the struct number has 8 bits but the limit is 256 structs. The 256th struct gets size 0 without an error (254 and 255 are right, 257 is
refused). Fix: refuse the 256th too. The table removes the limit later only if the integer gets more bits.

## QUESTIONS FOR DAVE
None that stop the work. BUG-369 comes as the second landing and not the first, because the table is what makes its fix hold.
