# S3p3ax1 (valid code rejected, pre-existing; orchestrator logs it as BUG-215)

Repro: `probe/S3p3a/vp21.c`. `struct { int pa; int pb; } s; ... (&s)->pa = k + 1;` inside a function stops with
`dcc: fatal: MIR emission is required` (parent and child alike; host gcc/clang accept it). Reads and compound
assignments through `(&s)->member` fail the same way. The same statements on a named struct (`probe/S3p3a/vp23.c`)
compile, and so does `s.pa`: only `->` applied to the address of a function-local anonymous struct (the one
spelling of a pointer to such a type, since dcc has no `__typeof__`) is affected.

Cause (from the S3p3a trace, not fixed): the member type lookup for a `->` operand without a bound struct falls back to
`ast_unique_field_by_name`, which has always treated every member of a function-local anonymous struct as ambiguous
(each pass of the function created its own copy of the struct). S3p3a keeps that result explicit (the copies are
gone, the flag `StructDef.local_anon` makes it two matches) so output stays byte-identical; a real fix belongs to the
batch that gives `->` operands a bound struct type (Track T / S3p7).

The S3p3a regression test therefore has no `(&s)->member` expression.
