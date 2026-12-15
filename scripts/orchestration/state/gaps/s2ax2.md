# s2ax2 (stats nondeterminism, .MAC identical)

`DCC_BIND_STATS=1 dcc -fno-narrow` on a BLK1 seed 53998 (fn f3): `A5.ident_type_int` is 87 or 101 depending on
process memory layout (ASLR, MALLOC_PERTURB_, build flags). It is NOT introduced by S2a: the base 3f8af3b9 built with
`gcc -O1 -fsanitize=address,undefined` gives 101 on 16/16 runs, while the base production build gives 87 on 16/16
(S2a production build: mixed 87/101; S2a ASan: 101; S2a clang -O1 and -ftrivial-auto-var-init=pattern: 87).
No ASan/UBSan/MSan report in either. Some pointer-address-dependent decision (pointer comparison or pointer-keyed
ordering/hash in the AST-bind or symbol path, e.g. `ast_ident_symbol`/`hidden_sym`/`find_sym`) changes how often
`ast_expr_type_for_sizeof` falls through to TYPE_INT. Raw .MAC is identical in all variants.

Consequence: bind-stats census totals can differ by run on the same compiler; compare app counters, not totals.
Repro: `DCC_BIND_STATS=1 ./dcc -stack 4096 -fno-narrow seed53998.c -o x.mac` repeated.
