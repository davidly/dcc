# S3p3ax2 (valid code fatal under DCC_BIND_AUDIT=1, pre-existing)

Repro: `probe/S3p3a/cr2/a04.c` and the typedef line of `cr2/a01.c`:
`{ char gg; typedef struct { char c[sizeof(gg)]; } T; T t; ... }` (a block-local typedef of an anonymous struct whose
member bound names a block-local object that shadows a file-scope one). Plain compilation is correct; with
`DCC_BIND_AUDIT=1` the audit stops with `bind audit: line N declarator 0 't': type bound=X live=Y`. Parent and the
S3p3a build fail the same way; only the printed type ints differ (renumbering).

Cause: the audit compares the type the AST bind pass gave `t` with the live declaration; the bind pass of the enclosing
block sizes the struct from the outer `gg` before the replay has declared the block's own `gg`. Not fixed (parent
behaviour); the S3p3a regression test leaves the typedef shape out so the audit RG stays comparable.
