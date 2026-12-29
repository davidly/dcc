# Which trees hide a name (S6, part 4)

Measured on main 02e67cca with a copy of the compiler that logs the call chain
of every event, over the 929 programs in tests/, without options. The census
uses more programs and option sets, so its numbers are larger.

The guess in the prompt was right: not one event comes from a tree that is
lowered. All come from trees that are only looked at and then dropped.

| Look-ahead that builds the tree | A1.hidden_sym | files | A1.ident_hidden | files |
|---|---:|---:|---:|---:|
| Range of a function's result (`record_narrow_return_expr_if_simple`) | 160 | 20 | 528 | 19 |
| Narrowing of a loop counter (`try_narrow_for_counter`) | 150 | 9 | 94 | 9 |
| Narrowing of an int array (`try_narrow_local_int_array`) | 28 | 3 | 158 | 3 |
| The gate and scan of a `for` statement (`ast_scan_for_stmt`, `ast_process_statement`) | 8 | 2 | 4 | 1 |
| Inlining (`record_inline_function_if_simple`) | 1 | 1 | 2 | 1 |

## The first cause needs no tree

The look-ahead for the range of a result can use only expressions, `if` and
`return`. It parsed the whole body of every function without parameters that
returns a word, `main` included, and dropped the tree at the first declaration
or loop. Without a declaration in the body nothing can hide a name. A look at
the tokens now declines such a body first, so this cause cannot occur any more.

Counters in tests/ before and after:

| Counter | events | files |
|---|---|---|
| A5.ident_type_int | 2728 -> 1134 | 71 -> 21 |
| A1.ident_hidden | 786 -> 258 | 30 -> 13 |
| A1.hidden_sym | 347 -> 187 | 40 -> 16 |
| A2.deferred_types_binary | 194 -> 82 | 34 -> 11 |
| A2.base_unresolved | 159 -> 64 | 36 -> 11 |
| A12.call_result_int | 162 -> 127 | 12 -> 6 |
| files with any repair | | 173 -> 121 |

The dropped tree also left the result slots of its calls in the stack frame of
the function: 13 bytes in `main` of tbrstr, 16 in `main` of tsretmem.

## What was left

The two narrowing look-aheads walked their tree by spelling and read the declarations of the block only for names and types. On
branch s6-lookahead, the part that follows, they bind these declarations by the rules of the real build. Left after that are two
programs, tanonsz and tlocanon: trees rebuilt for inlining, which find an anonymous struct by name.
