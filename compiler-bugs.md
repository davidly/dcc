# dcc compiler bugs

## Open bugs

### Volatile frame objects reloaded after a store

dccpeep still removes a read of a `volatile` local, or of a `volatile` member
of a local, that directly follows a store of the same value
(`pass_remove_ix_store_reload_a` and `pass_remove_ix_store_reload_hl`). All
stores and all other reads are kept. Keeping these reads too makes `tcharbit`
28 cycles and 128 bytes and `tstarand` 15 cycles worse.

### Macro rescanning through another macro's argument

A self-referential macro can expand again when it reaches the rescan through
another macro's argument. Pre-expanding arguments as text loses the
suppression mark on the inner invocation.

```c
int f(int x) { return x * 10; }

#define f(x) (f(x) + 1)
#define g(x) f(x) * 2
#define MAX(a, b) ((a) > (b) ? (a) : (b))

g(g(1))             /* expected 442, dcc produces 482 */
MAX(f(1), MAX(2, 3)) /* expected 11, dcc produces 12 */
```

Direct self-reference is covered by [tmacrec.c](tests/tmacrec.c). The
remaining case needs suppression to survive argument substitution.

## Clang-oracle regressions

| Finding | Fix | Regression |
| --- | --- | --- |
| BUG-096, seed 2 | Accept 32-bit subscripts on function-pointer arrays | [tfpwidx.c](tests/tfpwidx.c) |
| BUG-097, seed 5 | Scale wide pointer offsets once at the target address width | [tptrwoff.c](tests/tptrwoff.c) |
| BUG-098, seed 15 | Run nested initializers at their declarations, including in full debug builds | [tdbgin.c](tests/tdbgin.c) |
| BUG-099, seeds 2010 and 2087 | Use the inner declaration's type in nested compounds | [tblkhide.c](tests/tblkhide.c) |
| Integer seed 282623 | Give generated peephole labels unique names | [test_dccpeep_reload_labels.py](scripts/tests/test_dccpeep_reload_labels.py) |
| Float seed 418814 | Preserve float division through type repair | [tfincdiv.c](tests/tfincdiv.c) |
| Float seeds 9428 and 11314 | Convert a deferred float compound result back to the integer lvalue before storing | [tfconv.c](tests/tfconv.c) |
| Float seed 14572 | Interpret signed integer constants at target width before folding them to float | [tfconv.c](tests/tfconv.c) |
| Integer seeds 5843 and 8128 | Parse expression statements that start with a literal | [tlitstmt.c](tests/tlitstmt.c) |
| Float seed 1102 | Bind a for-init scope to the declaration captured for that loop | [tforscop.c](tests/tforscop.c) |
| Integer seeds 411, 1182, 4166, 5013, and 7315 | Preserve lexical bindings and pointer types through deferred declaration replay | [tstatshd.c](tests/tstatshd.c) |
| Integer seed 4035 | Compare deferred block pointers as unsigned addresses across `0x8000` | [tptrbnd.c](tests/tptrbnd.c) |
| Integer seed 41 | Sign-extend character literals outside `#if` | [tfuzzcon.c](tests/tfuzzcon.c) |
| Integer seed 46 | Keep a wide offset-0 compound-literal member whole when the type fallback came from a zero-fill | [tfuzzcon.c](tests/tfuzzcon.c) |
| Integer seed 52 | Fall back to runtime code for constant division by zero in speculative local initializers | [tfuzzcon.c](tests/tfuzzcon.c) |
| Integer seed 65 | Drop a support probe's VLA allocation whose hidden slots differ from the replayed declaration | [tfuzzcon.c](tests/tfuzzcon.c) |
| Integer seeds 70 and 74 | Treat a comma operator in an array bound as a variable-length bound | [tfuzzcon.c](tests/tfuzzcon.c) |
| Integer seeds 84, 109, 333 and 381 | Give `*&x` the type of `x` so compound assignment and `>>=` through it are unsigned or 32-bit | [tfuzzblk.c](tests/tfuzzblk.c) |
| Integer seeds 134 and 257 | Step `++(*&q)` on a nested-block pointer by its element size | [tfuzzblk.c](tests/tfuzzblk.c) |
| Integer seeds 249 and 330 | Scale pointer differences involving nested-block pointers and VLAs by the element size | [tfuzzblk.c](tests/tfuzzblk.c) |
| Integer seed 222 | Compute `q[i] op= v` and `*(q+i) op= v` at full width for nested-block pointers to 32-bit elements | [tfuzzblk.c](tests/tfuzzblk.c) |
| Integer seeds 293 and 295 | Harness: do not judge stack-unchecked builds of a program that exceeds the stack limit | [test_clang_oracle_campaign.py](scripts/tests/test_clang_oracle_campaign.py) |
| Integer seeds 472, 486, 605, 639, 673, 797 and 800 | Swap an integer-constant subscript written before a nested-block pointer in a store, `++`/`--` or `op=` so the pointer is the base (previously an unsupported statement, then a two-byte store) | [tfuzzscp.c](tests/tfuzzscp.c) |
| Integer seed 517 | Type a deferred bit-field read from the pointer to its structure, not a same-named member of another structure | [tfuzzscp.c](tests/tfuzzscp.c) |
| Integer seeds 611 and 760 | Keep a block local that reads a wider global or parameter array out of byte narrowing, and narrow by the source name of a renamed local | [tfuzzscp.c](tests/tfuzzscp.c) |
| Integer seed 691 | Type `0[array]` as the element type so `>>` on an unsigned array element is a logical shift | [tfuzzscp.c](tests/tfuzzscp.c) |
| Integer seed 766 | Do not give a block-local array the dimensions of a global multi-dimensional array it hides | [tfuzzscp.c](tests/tfuzzscp.c) |
| Integer seeds 541 and 828 | Do not spill a live value into the frame bytes of an earlier block's VLA slots | [tfuzzscp.c](tests/tfuzzscp.c) |
| Integer seed 841 | Step and size `*(*&q)` as the block pointer's target | [tfuzzscp.c](tests/tfuzzscp.c) |
| Integer seed 980 | Resolve a block-local pointer that hides a global union array before looking up the element type | [tfuzzscp.c](tests/tfuzzscp.c) |
| Narrowing dependency | Do not byte-narrow a block-local array or scalar that is assigned from a parameter or global whose range the scan cannot see (`len[0] = n;` with `n == 300`); only an unsigned byte type bounds it. `tvla` and `tsvbmod` keep the full-width store and their cycle baselines moved | [tfuzzscp.c](tests/tfuzzscp.c) |
| Integer seeds 940 and 952 | Generator: convert the unsigned 16-bit operand of a `_Bool +=` so a 32-bit host int and a 16-bit dcc int agree | [test_clang_oracle_campaign.py](scripts/tests/test_clang_oracle_campaign.py) |
| Integer seed 1159 | Do not drop a `_Bool` post-decrement's byte store when a loop's dead-store pass owns the home slot | [tfuzzclo.c](tests/tfuzzclo.c) |
| Integer seed 1060 | Truncate a store through a block-local `_Bool *` to 0 or 1 | [tfuzzclo.c](tests/tfuzzclo.c) |
| Integer seeds 1071 and 1222 | Type `*&x` of a block-local or for-init object as `x` so the comparison is unsigned and 32-bit | [tfuzzclo.c](tests/tfuzzclo.c) |
| Integer seeds 1198 and 2277 | Accept an enumerator before a block-local pointer subscript (`E0[p] = v`) instead of stopping without a diagnostic | [tfuzzclo.c](tests/tfuzzclo.c) |
| Integer seed 1665 | Widen `0[p]` through a block-local `int8_t` pointer to the destination type | [tfuzzclo.c](tests/tfuzzclo.c) |
| Integer seed 1927 | Do not bind a scalar that reuses a closed block's VLA name to the VLA's object | [tfuzzclo.c](tests/tfuzzclo.c) |
| Integer seed 2161 | Resolve same-named member arrays of different structures under a block-local pointer to the right structure | [tfuzzclo.c](tests/tfuzzclo.c) |
| Integer seed 1480 | Move a stale object offset that overlaps a closed sibling block's array before backend temporaries reuse the promoted slot | [tfuzzclo.c](tests/tfuzzclo.c) |
| Integer seed 2971 | Retype `*(z + k)` of a block-local array so unsigned division and comparison use the element type | [tfuzzclo.c](tests/tfuzzclo.c) |
| Integer seeds 2540, 2612, 2779 and 2840 | Retype elements of a two-dimensional block-local array (`z[i][j]`) so comparisons and arithmetic keep the element width (`torascop` and `tfuzzscp` now add at full 32-bit width, and their checked cycles moved up accordingly) | [tfuzzclo.c](tests/tfuzzclo.c) |
| Integer seeds 1032, 2262, 2343, 2369 and 2889 | Generator: give a VLA a size that names an object, since a constant size overflows dcc's 16-bit `int` | [test_clang_oracle_campaign.py](scripts/tests/test_clang_oracle_campaign.py) |
| Integer seed 1744 | Generator: cast a `uint16_t` call result added to a `_Bool` local, as for other `_Bool +=` operands, because the 32-bit host sum of 1 and 0xffff does not wrap | [test_clang_oracle_campaign.py](scripts/tests/test_clang_oracle_campaign.py) |
| Integer seeds 2425 and 2468 | A `const` local initializer containing `sizeof` of a whole variable-length array printed a false `sizeof applied to a variable-length array is not supported` error from the speculative constant probe; the probe now declines silently and the initializer is computed at run time | [tfuzzclo.c](tests/tfuzzclo.c) |
| Integer seeds 5175, 5261, 6445, 6970, 8172 and 9882 | Treat a constant or local-variable first operand of a subscript as the index when the second is a block-local pointer (`(1 & 0)[p]`, `j[p]`, `(j)[p] \|= v`); it was rejected with `DCC-E0602` or read through the wrong base | [tfuzzcl2.c](tests/tfuzzcl2.c) |
| Integer seed 4166 | Resolve a member whose name two structures share (a bit-field in one, an array in the other) once the block pointer's type is known, and reapply the member metadata and pointee types to the loads that waited on it | [tfuzzcl2.c](tests/tfuzzcl2.c) |
| Integer seeds 9088 and 9758 | Take the type of an operand read through a block-local pointer (`cl->m3`, `*(p + 0)`) from the pointer's pointee when repairing a deferred comparison or bitwise operation, so its signedness and width are those of the member | [tfuzzcl2.c](tests/tfuzzcl2.c) |
| Integer seed 7015 | Same repair for a compound assignment whose right operand is `*(--q)` through a block-local pointer: a `_Bool ^=` of a 32-bit value was computed in 16 bits | [tfuzzcl2.c](tests/tfuzzcl2.c) |
| Integer seed 9976 | Do not convert the source of a struct assignment through a block-local pointer (`*g = g[0]`) to the struct type; it left the store without a MIR candidate (`MIR emission is required`) | [tfuzzcl2.c](tests/tfuzzcl2.c) |
| Integer seed 7703 | Accept `sizeof` of a variable-length array as a bare `if`, `while`, `do` or `for` condition instead of `DCC-E1002` | [tfuzzcl2.c](tests/tfuzzcl2.c) |
| Integer seeds 11451 and 15015 | Narrow a value assigned through `*&x` of a block-local to the pointee, including a compound assignment and a used (`return *&b = 0x107`) result | [tfuzzcl3.c](tests/tfuzzcl3.c) |
| Integer seeds 14009 and 19029 | Type an element of a member array whose name two structs share from the resolved index address, and resolve that member early when it is indexed | [tfuzzcl3.c](tests/tfuzzcl3.c) |
| Integer seeds 13092 and 14466 | Infer the pointee of `*(++(*&q))` and `*(--(*&q))` again after pointer-step scaling; the access loaded an int | [tfuzzcl3.c](tests/tfuzzcl3.c) |
| Integer seed 12231 | Do not narrow a `register` scalar to a byte when `sizeof` names it | [tfuzzcl3.c](tests/tfuzzcl3.c) |
| Integer seeds 17464 and 19511 | Keep one VLA restore point per forward `goto`, so a goto out of a block with no VLA no longer takes the restore meant for a later block that has one (the stack pointer came from an unset slot and the program hung) | [tfuzzcl3.c](tests/tfuzzcl3.c) |
| Integer seed 14113 | Give a by-value struct argument `*p`, with `p` a block-local pointer, its struct type once the pointee is known; the call pushed the address, shifting every later K&R parameter | [tfuzzcl3.c](tests/tfuzzcl3.c) |
| Shape matrix over block-local lvalues | Refresh K&R argument types after pointee inference (`**pp`, `s.m`, `*q` passed to an unprototyped function) | [tfuzzcl4.c](tests/tfuzzcl4.c) |
| Shape matrix over block-local lvalues | Narrow a store through a member name two structs share when its value is used; step a used narrow prefix `++`/`--`; scale `&1[a]`; parse `*(q += n)` as an operand; narrow a used assignment through `**pp`, `*q++`, `*++q`, `*(1+q)` and member-array elements | [tfuzzcl4.c](tests/tfuzzcl4.c) |
| Integer seeds 11480, 17464 and 19020 | Type a 32-bit read, arithmetic and compound assignment through a block-local `**pp`, `pp[0][0]` and `*pp[0]` from the pointer it starts at; the operation ran as 16-bit int and lost the high word | [tfuzzcl5.c](tests/tfuzzcl5.c) |
| Generator `blockptr`/`ptrstep` batches | Accept `**(*&pp)` and `*((*&q) += n)` for block-local pointers instead of stopping with an unsupported-statement error | [tfuzzcl5.c](tests/tfuzzcl5.c) |
| Generator `blockptr` batches (seeds 13085, 19026) | Accept `&(7)[a]` and `&3[a]` in static initializers | [tfuzzcl5.c](tests/tfuzzcl5.c) |
| Integer seeds 20224, 20510, 21734, 22015, 23055, 23467, 23477, 24173, 24270, 24777, 25143, 25467, 25675, 26042, 26378 and 26421 | Type a used `++`/`--` through a block-local pointer from the pointer it starts at; a `uint8_t`/`uint16_t` result kept the int type and a `_Bool` result was 2 instead of 1 | [tfuzzcl6.c](tests/tfuzzcl6.c) |
| Integer seeds 20181, 24861 and 26432 | Step a block-local `uint32_t **` pointer and read its 32-bit target at full width | [tfuzzcl6.c](tests/tfuzzcl6.c) |
| Integer seeds 20536 and 20797 | Type `/=`, `%=` and comparisons through a block-local `uint32_t **` as 32-bit | [tfuzzcl6.c](tests/tfuzzcl6.c) |
| Integer seeds 21129, 22221 and 25490 | Widen a comparison with a 32-bit member of a block-local aggregate, and a `_Bool` result of 32-bit arithmetic, instead of truncating the operand through an int or `uint16_t` conversion | [tfuzzcl6.c](tests/tfuzzcl6.c) |
| Integer seed 25628 (peep only) | Keep the frame store of a parameter whose address is formed as `push ix / pop de / add hl,de` in dccpeep's dead-IX-store pass | [tfuzzcl6.c](tests/tfuzzcl6.c) |
| Found while reducing seed 69981 | Pass a scratch result pointer when a call returning a struct or union is discarded, including as a `(void)` cast or the left of a comma | [tdiscagg.c](tests/tdiscagg.c) |
| Found while discussing the deferred block-local design | `sizeof(struct T)` naming a tag only a nested block defines or shadows gave 1 or the outer tag's size, and `&v.n - &v.m` divided by the outer tag's member size: bind the block's tags while the AST is built (see the next row) and defer pointer differences whose operands are members of an unreplayed local; constant expressions such as `sizeof(char[K])` took the outermost enumerator `K` instead of the innermost one: look enumerators up newest-first | [tblkdtag.c](tests/tblkdtag.c) |
| Found probing block-local tags with clang | A cast, `offsetof`, `sizeof(*(T *)p)` or compound literal naming a tag that only a nested block defines or shadows used the outer tag, or failed to compile with `unknown field`/`unsupported AST statement`: the AST build parsed the type name before the block was replayed. Bind each block's struct, union and enum definitions while the AST is built (tag scopes now track the blocks the build has entered; replay finds the same tag by definition position) and drop the deferred `sizeof(type)` path they made redundant | [tblkdtag.c](tests/tblkdtag.c) |
| Found probing block-local tags with clang | A struct or union tag defined in a `for` initializer (a clang/GNU extension; C99 allows only objects there) was not bound while the body was built, so `sizeof`, casts and `offsetof` in the body used the outer tag, and after the loop the tag stayed visible until the enclosing block ended. The build now scopes the statement's tags like a block's, replay files them under a depth of their own until the loop ends, and the support probe that replays the init no longer leaves its enumerators and tags behind | [tblkdtag.c](tests/tblkdtag.c) |
| Integer seed 53984 | Refresh variadic argument types again after block-local member types are repaired, so `~h0->m1` is not narrowed to int | [tblkdefr.c](tests/tblkdefr.c) |
| Integer seed 69981 | Normalize a deferred-typed block-local to bool when passing it to a `_Bool` parameter | [tblkdefr.c](tests/tblkdefr.c) |
| Integer seed 67067 | Type `*(blockarray + i)` operands by the array element during `?:` repair, so a negative comparison stays signed | [tblkdefr.c](tests/tblkdefr.c) |
| Integer seeds 58672 and 66456 | Widen a narrowed binary whose operand is repaired to a wider constant or conversion, so it does not read past the frame | [tblkdefr.c](tests/tblkdefr.c) |
| Integer seeds 59094, 59524, 60437, 60451 and 62430 | Generator fault: `_Bool += uint16_t` differs from clang's 32-bit int, so `st_ptrstep` and `st_walk` cast the operand as `bool_sum_operand` does elsewhere | [clang_oracle_gen.py](scripts/clang_oracle_gen.py) |
| Found probing struct arguments | `va_arg(ap, struct T)` failed with `MIR emission is required`: the AST build cast the builtin's result to `T *` but neither the gate nor MIR lowering accepted the dereference as an aggregate. The cast now lowers to the cursor, which then advances by the struct's pushed size (one byte pads to a word), and the struct-address and member-base gates accept it, so assignment, `.member`, by-value arguments and declaration initializers all work | [tvastruc.c](tests/tvastruc.c) |
| Found probing struct arguments | A local struct or struct-array initializer that mixed a struct value with braced elements, such as `{ v, { 7, 8 } }`, failed with `malformed initializer expression`, and `{ v, v }` copied nothing. A struct-valued element (object, dereference, member, index, call, compound literal, parenthesised value) is now built first and copied whole when its type matches the element; anything else is rewound to the member reader | [tvastruc.c](tests/tvastruc.c) |
| Found probing struct arguments | An enum defined in a `for` initializer reported `use of undeclared identifier` for its enumerators in the body or condition, or `MIR emission is required`. The for statement now folds its own enumerators to constants while it is built, as a block's do, and drops them after the loop | [tvastruc.c](tests/tvastruc.c) |
| Found probing struct arguments | A struct declaration initializer with side effects in a loop body, such as `struct p2 q = *pp++;`, ran twice because the hoisted probe copy at function entry was not neutralized | [tvastruc.c](tests/tvastruc.c) |
| Found probing struct arguments | A conditional whose arms are struct values (`struct S v = n ? make(1) : make(2);`, or with lvalue arms, nested conditionals, or as an assignment source, by-value argument, array-initializer element, return value or `.member` base) failed with `MIR emission is required` or `unsupported ... expression`. The AST build now types a conditional of two same-struct arms as that struct, the gates accept it, and MIR lowers it to the address of whichever arm ran, with a call arm returning into a frame temporary | [tstrcond.c](tests/tstrcond.c) |
| Found probing struct arguments | A struct returned through a function pointer (`fp(3).a`, `take(fp(3))`, `v = fp(4)`, a discarded `fp(3);`) failed with `unsupported expression statement`. A discarded `(*fp)(3);` passed the AST gate but failed MIR verification with `instruction has no indirect callee`. The AST gate now accepts struct-returning indirect calls wherever a struct value is consumed, and MIR passes the hidden result pointer and calls through `__call_hl` | [tstrval.c](tests/tstrval.c) |
| Found probing struct arguments | A comma expression or an assignment used as a struct value (`(calls++, mk(4)).a`, `(v = n ? a : b).a`, `x = (y = z)`) failed with `unsupported expression statement`. They are now struct values bound at AST build: a comma evaluates its left side for effect and yields its right side's address, an assignment copies and yields the destination | [tstrval.c](tests/tstrval.c) |
| Found probing struct arguments | A pointer conditional whose condition is a `long` or `float` (`(n ? &a : &b)->a` with `int32_t n`) was declined by the AST pointer-expression gate, which only accepted a plain-int or pointer-word condition | [tstrval.c](tests/tstrval.c) |
| Found probing struct arguments | `va_arg(*q, struct T)` and other struct `va_arg` calls whose cursor is not a plain `va_list` variable were emitted as a call to an undefined `___va_arg` and failed at link time. They now lower like any other cursor (see the `va_start`, `va_arg`, `va_end` row below) | [tvatyp.c](tests/tvatyp.c) |
| Found probing struct arguments | Assigning to, or incrementing, a conditional or a `.member` of a conditional or call result (`(n ? a : b).x = 1`, `make().x++`) was accepted and stored into a temporary. It is now rejected with `expression is not assignable` | [cond-member-assign.c](tests/diagnostics/cond-member-assign.c) |
| Found probing struct arguments | A struct value from a comma, assignment or conditional (`take((a = b))`, `take((c++, b))`, `take(arr[c] = a)`) failed with `unsupported expression statement` as a by-value argument, and the same shapes failed with `unsupported return expression` as a returned value (`return (a, b);`, `return x = a;`), with `unsupported expression statement` as a variadic argument (`vf(0, mk(1))`, `vf(0, c ? a : b)`) and as a discarded statement (`c ? a : b;`, `(void)(c ? a : b);`, `*p;`, `arr[c];`). Every consumer now takes a struct value through the one struct-value predicate: the argument, return and initializer-element gates no longer special-case calls and conditionals, and a discarded struct value is evaluated for its address side effects only | [tstrval2.c](tests/tstrval2.c) |
| Found probing for-init declarations | A tag or enum declared without an object in a for initializer is accepted, and a nested for may redefine its outer for's enumerators (the replay now scopes them like the build) | [tforinit.c](tests/tforinit.c) |
| Found probing capacity | Per-function tables for block declarations, scopes, renames and for statements no longer have fixed 1024/128/256 limits that silently dropped placeholders or aborted valid programs | [tcapblk.c](tests/tcapblk.c) |
| Found probing builtins and calls | A function declared in a block (or with extern) was skipped as text and never bound, so its calls were typed int: a 32-bit or float result was truncated and a struct or pointer result was declined. The declaration now declares the function symbol when the block is built | [tblkfdec.c](tests/tblkfdec.c) |
| Found probing static locals | A static local function pointer, or array of them, was not parsed as a declarator (undeclared identifier, malformed statement, or no storage) | [tstfptr.c](tests/tstfptr.c) |
| Found probing initializer forms | Omitted array dimensions are counted from designators, `T g[][2]` locals work, a local `char t[2][4] = {"ab","cd"}` is filled, a non-constant bit-field element is kept next to constant ones, and `.two = { [1].b = 8 }` parses | [tinitfrm.c](tests/tinitfrm.c) |
| Found probing declarators | A pointer to array (`int32_t (*q)[3]`) lost its row: `sizeof *q` was the element size and a row difference (`row - c[0]`) or a function returning a pointer to array (`sizeof *f()`, `f()[i][j]`, `(*f())[j]`) was declined or mis-scaled. The AST node carries the row geometry now | [tptarow.c](tests/tptarow.c) |
| Found probing compound literals | Unsized array literals take their extent from the initializer (also two-dimensional and file-scope ones), sizeof of a literal folds without evaluating it (also `sizeof (T[n]){...}`), a literal nested in another literal's call argument inside a block has its own frame storage, and the address of a pointer literal, or a pointer-array element at offset 0, is initialised as a pointer | [tcmplit.c](tests/tcmplit.c) |
| Found probing builtins | `va_start`, `va_arg` and `va_end` accepted only a plain local `va_list` (`*q`, `s.ap`, `aps[i]` and `p->ap` failed or were mis-lowered), `va_copy` did not exist, and a struct, pointer or dereferenced `va_arg` result was a recognised macro shape rather than a typed expression. They are now typed AST nodes bound at build (a non-lvalue or non-`va_list` cursor is a diagnostic, [va-arg-lvalue.c](tests/diagnostics/va-arg-lvalue.c)) and are never lowered as a call; a plain frame-local cursor keeps its exact code. A `va_list` declared in a nested block is still declined | [tvatyp.c](tests/tvatyp.c) |
| Found binding at AST build (BUG-100) | A braced string initializer of a one-dimensional `char` array (`char s[5] = {"abcd"}`, `char u[] = {"abcd"}`, `static char t[5] = {"wxyz"}`, `(char[5]){"wxyz"}`, `(char[]){"abcd"}`, a struct member, a row of a two-dimensional array) was ignored and left garbage, and an unsized one or an unsized literal had extent 1. The one string reader now takes the literal plain or braced for every array context, and the extent comes from the same reader | [tbrstr.c](tests/tbrstr.c) |
| Found binding at AST build (BUG-101) | `sizeof` of a compound literal in a file-scope constant expression (`static int n = sizeof((struct T[3]){ ... });`, also unsized, scalar and `sizeof (T[]){...}`) was `unsupported sizeof expression`. The file-scope evaluator now binds the literal's extent with the helper the AST build uses | [tszcl.c](tests/tszcl.c) |
| Found binding at AST build (BUG-104) | A string initializer longer than a one-dimensional `char` array (`char a[2] = "abc";`, `{"abc"}`, local, static local, file scope, concatenated literals) was accepted and truncated, and at file scope emitted three bytes for a two-byte object. It is now `DCC-E0903 string initializer too long for char array`, as the struct member and 2-D row forms already were; a string that fills the array exactly (no NUL) is still valid | [string-initializer-too-long-array.c](tests/diagnostics/string-initializer-too-long-array.c) |
| Found binding at AST build (BUG-105) | A local struct with a two-dimensional `char` member initialised with plain string rows (`struct S s = { {"ab", "cd"}, 7 };`, also a nested struct member, an array of such structs, a three-dimensional member, `[1] = "xy"` and mixed plain and braced rows) stored the string addresses in the member instead of the characters. The member's row loop now takes a row string with the one string reader | [tstr2d.c](tests/tstr2d.c) |
| Found binding at AST build (BUG-106) | A row of a multi-dimensional array member (`t.m[0]` for `char m[2][3]`, also `p->m[i]`, `o.in.m[1]`, `arr[k].m[1]`, `int`/`short` and three-dimensional members) used as a value (call argument, initializer, assignment, `t.m[1] + 1`) was `unsupported expression statement`. A member that is an array now carries its declared row geometry from the AST build, so its rows decay like the rows of a plain array | [trowarg.c](tests/trowarg.c) |
| Found probing designators | A chained designator at the top level of a local struct array initializer (`struct P v[3] = { [1].b = 8, [2].a = 5 };`, `[i].m[j]`, `[i].m.n`) was rejected with `DCC-E1107`; it now shares the designator-chain walker the struct-member form uses, and zero fills only the parts of an element that no entry set | [tdsgn2.c](tests/tdsgn2.c) |
| Found probing block declarations | A function returning a pointer to a function declared in a body (`int16_t (*pick(int16_t))(int16_t);`) parsed its parameters as the enclosing function's and dropped the locals declared before it; it now declares the function as a prototype | [tfnptrb.c](tests/tfnptrb.c) |
| Found re-reviewing struct values | A struct-valued `?:` read the type of its first operand after the instruction array could grow while the join was emitted (a use after realloc, invisible in normal builds) | [tcondst.c](tests/tcondst.c) |
| Found compiling many nested blocks with `-gline` (BUG-112) | `-gline` compile time grew about as the 2.5th power of the number of block scopes in a function (`tests/tcapblk.c` took 64 s, 12.6 s now). Every debug event re-emits a `;@dcc-loc` record for every declaration so the output is quadratic in size by design, but each record also re-resolved its object by name with a linear scan of the declarations and bindings (cubic), formatted it with `printf`, and every candidate stream was copied and hashed byte by byte. The per-declaration lookup and record prefix are now computed once per function, streams are copied, scanned and hashed in bulk, and a deferred body is copied with `fread`/`fwrite`. The `.MAC` is byte-identical | [tcapblk.c](tests/tcapblk.c) |
| Found binding at AST build (BUG-111) | A nested pointer-to-array declaration (`{ int (*pa)[4]; }`) left its row geometry in `g_ptr_array_*`, and a later scalar local of the same function took it into its `-g` `;@dcc-var` line (`8 0 "4"` instead of `0 0 ""`), because the narrowing look-ahead's speculative parse did not restore that state. It now restores the `g_ptr_array_*` family and the typedef and direct function-pointer prototype globals as well | [test_line_debug.py](scripts/tests/test_line_debug.py) |
| Found reviewing the declarator look-ahead (BUG-150) | In `row a, b;` with `typedef int row[4];`, a nested block that declares anything made `b` a scalar (`sizeof(b)` was 2, `b[2] = 3;` was DCC-E0602 unless `-fno-narrow`): the narrowing look-ahead's speculative parse overwrote the typedef array geometry (`g_typedef_array_*`, `g_typedef_base_type`, `g_typedef_is_func`) that the next declarator of the list reads. The look-ahead now restores the whole typedef state | [tregdecl.c](tests/tregdecl.c) |
| Found probing typedef arrays (BUG-151) | A local declared through a multi-dimensional array typedef (`typedef int16_t grid[2][3]; grid q;`) kept only the typedef's total length, so every `q[i][j]` statement (`for`, `while`, `if`, expression) was DCC-E1002; `grid pa[2]` appended the typedef's total length as one dimension instead of its dimensions, and a local `grid *p` was an array of pointers (`sizeof` 12) rather than a pointer with the row geometry of `T (*p)[2][3]`. A typedef array as a struct member (`struct { vec v; grid g; }`) had no array shape at all (`h.v[3]` was DCC-E0602), and a struct whose last member was a typedef array became an array typedef itself (`sizeof` wrong, `a.k = 3` DCC-E1002); the typedef facts are now saved around a tag body. The declaration now carries the typedef's dimensions and row stride exactly as the spelled-out declarator does; a dimension count past 12 is DCC-E0603 ([typedef-array-too-many-dims.c](tests/diagnostics/typedef-array-too-many-dims.c)). A pointer to pointer or array of pointers over a typedef array was declined until the rows got a type (BUG-277) | [ttdgrid.c](tests/ttdgrid.c) |
| Found binding at AST build (BUG-107) | A designator chain on a multi-dimensional array initializer (`int16_t a[2][2] = { [1][0] = 3 };`, also three-dimensional, `{ [1][0] = 3, 4 }`, a row string `[2] = "ab"`, an unsized outer dimension) was `DCC-E1107` for a local array, and the extent of an unsized one ignored the chain. One chain parser serves the local and file-scope walkers, and the extent scan follows it | [tmdarr1.c](tests/tmdarr1.c) |
| Found binding at AST build (BUG-108) | A designator that subscripts a multi-dimensional array member (`.m[1][0] = 3`, `.m[1] = {...}`, `[i].m[j][k] = v`, `.m = { [1][1] = 9 }`, `.name[1] = "ab"`) was `DCC-E1002`, locally and at file scope. A member array walked with forward designators also left the skipped elements as garbage; they are zeroed now | [tmdarr2.c](tests/tmdarr2.c) |
| Found binding at AST build (BUG-109) | A multi-dimensional array of structs with nested braces (`struct P w[2][2] = { {{1, 2}, {3, 4}}, {{5, 6}, {7, 8}} };`, partial rows, `[i][j]` and `[i][j].m` designators, an unsized outer dimension, three dimensions, structs holding arrays) was `DCC-E1003` locally and `DCC-E1103` at file scope. The local and file-scope walkers follow the array's dimensions, and a `[k]` designator names row k. The older flattened form that gives one brace group per struct still works | [tmdarr3.c](tests/tmdarr3.c) |
| Found probing initializers (BUG-161) | The last row of a file-scope or static array with an omitted outer dimension was not zero-padded when a designator named only part of it: the inferred `sizeof` was right but only the designated elements were emitted, so the row's tail read the next object. The image is now zero-filled to the inferred extent, as the sized-array path already does, before the object size is derived | [tinitpad.c](tests/tinitpad.c) |
| Found probing initializers (BUG-160) | A later braced initializer for an entire row, sub-array or struct at file scope or in a function-scope `static` did not clear an earlier designated element it covered (C99 6.7.8p19/21): `struct P w[2][2] = { [0][1] = {1, 2}, [0] = { {3} } };` left `w[0][1]` set, and `.m[1][1] = 1, .m[1] = {3}` left `m[1][1]` set. The image now tracks its covered byte count, and a brace group that names a whole sub-object replaces its overlapping entries with zeros before parsing the group, so sibling rows, fields and objects survive and a designator that names one element never resets the whole row | [tinitovr.c](tests/tinitovr.c) |
| Found auditing the bound declarations (BUG-180) | A function-pointer array declarator (`int (*fa[2])(int);`) never set its own array geometry, so a block-local one took the dimensions of the declarator before it (`int a[7]; int (*fa[2])(int);` emitted `-g` metadata with length 7 for `fa`). It now records its own single dimension, local and static | [test_bind_audit.py](scripts/tests/test_bind_audit.py) |
| Found auditing the bound declarations (BUG-181) | A tag a block defined after naming it elsewhere in the same scope (`struct Ta *(*f)(struct Tc *); struct Ta {int a;} x; struct Ta y;`), or a tag a for-init declaration named first and its body then defined (`for (struct Tc *v = 0;;) { struct Tc {int a;} o; struct Tc *p = &o; p->a; }`), resolved later `struct Tc` mentions to the incomplete forward entry instead of the definition, so `p->a` was rejected with "unsupported for statement". Looking a tag up now prefers the definition over a for-init entry, and rebinding a definition by position retires the earlier mentions of its scope | [test_bind_audit.py](scripts/tests/test_bind_audit.py) |
| Found reviewing the for-init identity (BUG-190) | The legacy M1 range rewrite of a function- or block-scope `static` (internal name `#__sl`) ran to the end of its function, so a later for-init variable of the same name (`static int i = 1; ... for (unsigned short i = 0; ...) ...; return r + i;`), and the loops nested in it, were rewritten to the static's storage: the loop counted in the static (`11 3` instead of `13 13`) and the static's value changed between calls. For-init integer scalars now carry a declaration id, so the identity pass resolves them to their own slot before M1 runs | [tfisttc.c](tests/tfisttc.c) |

| Found reviewing the for-init identity (BUG-191) | A local declared in a nested block or a `for` initializer with the name of a file-scope or outer enumeration constant (`enum { n = 6 };` then `{ int n = 1; if (n < 4) r = 1; }`, `for (int n = 1; n < 2; n++)`, also unsigned char, long, pointer, array, struct, float, `static` and typedef locals) was read as the constant, so the test folded and the loop never ran. The identifier is bound when it is built: a nested declaration of its spelling hides the constant for every later pass. An enumerator declared in a block nearer than a function-scope variable also hides it now, a for-init declaration hides such an enumerator in turn, and a `const` initializer naming a parameter or local reads it rather than a same-spelled file-scope enumerator | [tenumshd.c](tests/tenumshd.c), [tenumsh1.c](tests/tenumsh1.c) |
| Found reviewing the for-init identity (BUG-192) | The `f31075` form of BUG-191: an inner `for (unsigned int n = 1; n < 4; ++n)` with `enum { n = 6 };` in scope never ran | [tenumsh2.c](tests/tenumsh2.c) |
| Found probing inline functions (BUG-211) | A small `static inline` callee that reads a file-scope object, calls a function, or takes `sizeof` of a global name (`sizeof(garr)`) was inlined against the caller's same-named local, parameter, `static`, nested-block local or function pointer, because the MIR inline clone re-resolved each callee identifier by name in the caller's scope (`int a = 10; addg(3)` read the local `a`; a caller `int (*helper)(int)` took the call `helper(x)`; `sizeof(garr)` measured the caller's `int garr`). The clone now binds an identifier that is neither a parameter nor the callee's local to the file-scope symbol the callee was parsed with whenever the caller declares a local of that name (or its scope resolves the name differently), by the compiler-only name `#G<index>` of the global, which fits the 63-character MIR name field whatever the global's spelling; output differs from the old compiler only where a caller declares such a local (and in a caller with more than 128 distinct identifiers, only for names it really declares). Not fixed here, a known residual deferred to S3p7: `sizeof` of an indexed global in an inline callee (`sizeof(tab[0])`, and so `sizeof(tab) / sizeof(tab[0])`) still measures a same-named caller array, because the `AST_INDEX` branch of the `sizeof` lowering copies the plain name; also `&param` with a non-lvalue argument and `sizeof(param)` keep the parent's behaviour | [tinlcap1.c](tests/tinlcap1.c), [tinlcap2.c](tests/tinlcap2.c), [tinlcap3.c](tests/tinlcap3.c), [tinlcap4.c](tests/tinlcap4.c), [tinlcap5.c](tests/tinlcap5.c), [tinlcap6.c](tests/tinlcap6.c) |
| Found probing shift counts (BUG-212) | The used value of a compound shift of a 16-bit memory lvalue (array element, pointer dereference, struct member) by a count wider than a word that was typed only after lowering (`{ long y = n; r = (long)(a[1] <<= (y, y)); }`: a nested-block `long` or `unsigned long` reached through a comma expression or another non-deferred shape) was the untruncated 32-bit shifted value (`a5a50` instead of `5a50`), because the deferred-type resolution widened the shift to the count's type. A shift now never takes a type wider than a word from its count, so such a shift stays a word shift: the value is right and the code and the COM are smaller | [tshlcnt.c](tests/tshlcnt.c) |
| Found probing function-local anonymous structs (BUG-214) | A valid program with well over a hundred functions (tests/tanonmax.c has 180) that each declare one function-local anonymous `struct`/`union` stopped with `dcc: fatal: too many structs`: every pass over a function (the scan before code generation and the real parse) created its own struct-table entry for each such definition, so every one cost two or more of the 256 entries and none was ever reused. Each pass still parses the body exactly as before, but when the entry just made has the same members as the one an earlier pass made for the same source position it is folded into that one, so a definition costs one entry. `-g`/`-gline` output loses the dead duplicate `;@dcc-struct`/`;@dcc-field` records and renumbers the struct ids, nothing else | [tanonmax.c](tests/tanonmax.c), [tlocanon.c](tests/tlocanon.c), [tlocansz.c](tests/tlocansz.c) |
| Found probing narrowing windows (BUG-270) | A local `int` array or scalar was narrowed to an unsigned byte although a wide value reached it through a write the narrowing scan never sees, so the byte store truncated it (`int e; e = 300; { int a[10]; a[0] = e; ... }`). The scan reads only the text from the declaration to the end of the block, so a dependency assigned before that window, in an enclosing scope or the same scope, was taken as trusted. A local dependency now declines the narrowing when its name is mentioned between its own declaration and the window, and a `static` or other non-local dependency declines unless it is an unsigned byte, which bounds every write by type. Corpus output is unchanged | [tnarwin1.c](tests/tnarwin1.c), [tnarwin2.c](tests/tnarwin2.c), [tnarwin3.c](tests/tnarwin3.c) |
| Found probing narrowing windows (BUG-271) | The same blind spot for a write that lies after the window but runs before it: inside an enclosing loop (the read guarded on the first pass), through a backward `goto`, or for a `static` that keeps the previous call's value (`gt1` returned 45 instead of 301). When the window sits in a nested block of the dependency's block, any mention of the dependency, or of a macro that could name it, in the rest of that block now declines the narrowing, so a later write is no longer hidden. Corpus output is unchanged | [tnarwin2.c](tests/tnarwin2.c) |
| Census of the binding guesses | Reach a member through a pointer declared in a nested block (`(*pp)->l`) when the block declares a tag with a field of that name; it was rejected | [ttagmem.c](tests/ttagmem.c) |
| Census of the binding guesses | In a nested block, scale a pointer difference used in a sum (`(q - la) + 1`), take a member array on the right of a subscript (`(k + 0)[b.v]`), and do not take a member name for a declaration when an enumerator has the same name. At function scope, step within a row of a two-dimensional array (`*(t[1] + k)`, `(*(t + 1))[k]`) | [tblkpar.c](tests/tblkpar.c) |
| Census of the binding guesses | Give a for-init integer that hides a struct, array, pointer, `float`, wider integer or integer of another sign its own type; it was read as the hidden object, or rejected (DCC-E0920 for an assignment over a pointer) | [tforhid.c](tests/tforhid.c) |
| Performance check of the frame-scan fix | Keep frame storage for the locals of a statement that only the final pass accepts; expression spills shared their slots and overwrote them | [tscanfrm.c](tests/tscanfrm.c) |
| Typing hidden names from their declarations | Read a `for` variable that is `const`, `volatile`, `float`, a struct, a pointer or an array, or an `int32_t` over a hidden `int8_t`, by its own type, and take `sizeof` of it. It was read as the hidden object, or rejected (DCC-E0602) | [tfortyp.c](tests/tfortyp.c) |
| Typing hidden names from their declarations | Let an object or parameter hide a typedef name: `(T) + 1` was a cast, and `T *= 2;` was rejected (DCC-E1104) | [ttdhide.c](tests/ttdhide.c) |
| Found binding names by declaration (BUG-288) | In a nested block, a local with a name of 32 characters or more was `undeclared`, two nested locals with a name of 61 were one variable, sibling statics with a name of 55 shared their storage, and a static with a name of 50 could not hide another | [tlongnam.c](tests/tlongnam.c) |
| Found binding names by declaration (BUG-289) | A parameter or local named `stdin`, `stdout` or `stderr` was read as the stream's constant | [tbug289.c](tests/tbug289.c) |
| Found binding names by declaration (BUG-290) | An enumerator declared at the top of a function did not hide a file-scope object of the same name, and one declared in a block did not hide it after a declaration whose initializer named the enumerator | [tbug290.c](tests/tbug290.c) |
| Found binding names by declaration (BUG-291) | dccpeep dropped the load of a local when it turned a compare with a small constant into a byte test, though a later statement read the register | [tbug291.c](tests/tbug291.c) |
| Found binding names by declaration | The size of a member of an anonymous struct in a nested block could not name a local (DCC-E1002) | [tanonsz.c](tests/tanonsz.c) |
| Found binding names by declaration (BUG-294) | A function declared in a block of a `static` function was taken for a static one, and its call did not assemble | [tblkext.c](tests/tblkext.c) |
| Known-bug reproducer (BUG-164) | An automatic array of structs with written dimensions read each brace group as one struct instead of a row (`struct P w[2][2] = { {1, 2}, {3, 4} };`), and rejected a row of more scalars than one struct holds | [tbug164.c](tests/tbug164.c) |
| Found counting omitted array lengths (BUG-303) | A string in a `char` array of three or more dimensions without a brace around its row (`char a[2][2][4] = { "ab", "cd" };`) stored the bytes of its address | [tstrrow.c](tests/tstrrow.c) |
| Found reviewing `sizeof` (BUG-304) | `sizeof` in a `typedef`, a type name or a `case` label of a nested block measured the outer object of the same name | [tbug304.c](tests/tbug304.c) |
| Found reviewing `sizeof` (BUG-305) | A member of a struct in a function whose bound measures a local (`struct { int8_t m[sizeof a]; }`) had size 1 | [tbug305.c](tests/tbug305.c) |
| Found reviewing `sizeof` (BUG-309) | In a nested block a `_Static_assert`, a `typedef` or an `enum` that mentions an object, or an `enum` of more than 12 names, hid the object: an assignment to it was rejected | [tbug309.c](tests/tbug309.c) |
| Found reviewing `sizeof` (BUG-310, BUG-313) | `sizeof L"abc"` counted bytes instead of wide characters, `sizeof *n` of an array of pointers gave the size of what they point to, and `sizeof *v` of a two-dimensional VLA that of an element | [tbug310.c](tests/tbug310.c) |
| Found reviewing `sizeof` (BUG-311) | An array whose bound or designator has `sizeof` of an array typedef took the typedef's dimensions as its own (`typedef int8_t R[5]; int8_t c[sizeof(R)];` had 25 bytes) | [tbug311.c](tests/tbug311.c) |
| Found counting omitted array lengths (BUG-312) | A comma after the last value of a member array without its own braces was rejected in a static initializer | [tbug312.c](tests/tbug312.c) |
| Found reviewing `sizeof` (BUG-314) | A bound that measures a member of a parenthesized operand (`sizeof (*e).m`) was taken for a run-time value | [tbug314.c](tests/tbug314.c) |
| Known-bug reproducer (BUG-301) | The same in an array of rows of structs whose length the initializer gives (`struct T x[][2] = { {1, 2}, {3, 4} };`), also at file scope and `static`: the array got half its rows | [tbug301.c](tests/tbug301.c) |
| Known-bug reproducer (BUG-295) | A local array whose length only its initializer gives did not compile or got the wrong length when it was an automatic array of structs with a string and no inner braces (`{ "red", 1, "green", 2 }`), a `static` array of an array typedef, an array of function pointers, or had rows of wide strings | [tbug295.c](tests/tbug295.c) |
| Known-bug reproducers (BUG-297) | In a constant expression `sizeof` of a row (`*b`, `p->m[0]`, `c[0]` of a row pointer) gave the size of an element or less | [tbug297.c](tests/tbug297.c) |
| Known-bug reproducers (BUG-300) | In a constant expression `sizeof` rejected an operand with parentheses, a cast or a unary operator (`sizeof((a)[0])`, `sizeof(((struct S *)0)->m)`) | [tbug300.c](tests/tbug300.c) |
| Found reviewing `sizeof` (BUG-296) | An `int` array or `register` scalar kept in bytes showed the narrowed size to a `sizeof` in a declaration, a type name or a constant expression (`int16_t a[3], b[sizeof a];`) | [tnarsz.c](tests/tnarsz.c) |
| Known-bug reproducer (BUG-201) | A block enumerator did not hide a parameter or object of the same name in the initializers of a nested block | [tbug201.c](tests/tbug201.c) |
| Known-bug reproducers (BUG-196) | A for-init union or struct that hides an outer struct of another type was rejected (DCC-E0509) in its condition and step | [tbug196.c](tests/tbug196.c) |
| Known-bug reproducers (BUG-205) | A for-init pointer that hides a function-scope `static` read the wrong object | [tbug205.c](tests/tbug205.c) |
| Known-bug reproducers (BUG-209) | A for-init pointer did not hide a function-level struct local after an earlier statement and was rejected (DCC-E0602) | [tbug209.c](tests/tbug209.c) |
| Known-bug reproducers (BUG-210) | At function level, a use before a later same-named local read that local | [tbug210.c](tests/tbug210.c) |
| Known-bug reproducers (BUG-213) | `v >>= (y, y)` on a signed byte with an unsigned word count was a logical shift | [tbug213.c](tests/tbug213.c) |
| Known-bug reproducers (BUG-194), AST-binding fuzzing (S4fx02, S4fx06) | A block local or label spelled like a struct member was taken for it: "MIR emission is required" or a wrong result | [tmembnam.c](tests/tmembnam.c), [tbug194.c](tests/tbug194.c) |
| AST-binding fuzzing (S4fx05) | In `T a[] = {w}, w = 5;` in a nested block the first initializer read the later `w` | [tdeclvis.c](tests/tdeclvis.c) |
| AST-binding fuzzing (S4fx03) | An unnamed struct in a nested block whose member is named like a typedef, and arrays of unnamed structs, were rejected | [tanonblk.c](tests/tanonblk.c) |
| AST-binding fuzzing (S4fx04) | A function-pointer parameter named like a typedef was rejected, also in the result type of a function that returns a function pointer | [tprmtyp.c](tests/tprmtyp.c) |
| Found fixing S4fx03 | `*(i++, p)` and other pointer uses of a comma expression were rejected, also `p = (i = 0, b)` with an array `b` | [tcommapt.c](tests/tcommapt.c) |
| Found typing stores | A struct returned by a call and assigned to a struct of a nested block was rejected | [tstrcall.c](tests/tstrcall.c) |
| Found reviewing `sizeof` (BUG-319, BUG-320) | In a nested block, an `int` array or `register int` was rejected when its own declaration defines a tag and a later inner block defines another (`enum { K = 5 } k, x[K]; { enum { L } m; }`), or when the inner block declares a new function | [tprobenb.c](tests/tprobenb.c) |
| Found fixing BUG-316 (BUG-321) | A pointer set once to `&*a` of an array read the address instead of the element | [tbug321.c](tests/tbug321.c) |
| Found testing arrays of pointers (BUG-326) | In a function with more than 128 bytes of locals, the address of a variable-length array could be read from the wrong frame slot (`memcpy(a, a0, n)`) | [tbug326.c](tests/tbug326.c) |
| Found testing arrays of pointers (BUG-338) | In a local array of two or more dimensions, a step from the address of a row (`(&m[0])[1][0]`, `**(&m[i] + 1)`) moved by an element of it | [tbug338.c](tests/tbug338.c) |
| Found reviewing `sizeof` (BUG-339) | An enumerator whose value measures the name that it hides (`enum { z = sizeof z + 1 }; char x[z];`) was evaluated again and found itself: an array with that bound got too little storage | [tbug339.c](tests/tbug339.c) |
| Found reviewing `sizeof` (BUG-334) | In nested blocks, an array whose bound measures the array of the same name that it hides (`{ char x[4]; { char x[sizeof x * 2]; } }`) was rejected, or got the size of an outer one | [tbug334.c](tests/tbug334.c) |
| Found testing hidden names (BUG-341) | A pointer set once to the address of a local whose name hides a global array (`char z[3]; int f(int z) { int *p = &z; return *p; }`) gave its own value for `*p` | [tbug341.c](tests/tbug341.c) |
| Found testing hidden names (BUG-342) | In a block, a struct or union with a member that measures the name that its own declarator hides (`char z[3]; { struct T { char q[sizeof z]; } z; }`) got a wrong size, or was rejected | [tbug342.c](tests/tbug342.c) |
| Found testing hidden names (BUG-343) | An enumerator of a `static inline` function got a wrong value when it measures the name that it hides (`enum { z = sizeof z }`), and was reported as a duplicate when it hides a file-scope enumerator | [tbug343.c](tests/tbug343.c) |
| Found testing hidden names (BUG-327, BUG-344) | An enumerator did not hide a type name: with `typedef int x;`, `(x)-1` after `enum { x = 3 };` in a block was read as a cast | [tbug344.c](tests/tbug344.c) |
| Found reviewing BUG-319 (BUG-345) | An enumerator that hides an object of a nested block was read as that object in the declaration that defines it (`{ int d = 1; { enum { d = 6 } c = d; } }`) | [tbug345.c](tests/tbug345.c) |
| Found reviewing BUG-319 (BUG-346) | A loop condition on a local that hides a file-scope enumerator took the value of the enumerator: with `enum { b = 4 };`, `for (b = 0; b < 7; b++)` never ended | [tbug346.c](tests/tbug346.c) |
| Found reviewing BUG-319 (BUG-347) | When a block, a block inside it and a block beside it each declare a variable of the same name and type, the first two shared one variable (`{ int c; c = 1; { int c; c = 6; } f(c); } { int c = 2; }`) | [tbug347.c](tests/tbug347.c) |
| Found reviewing BUG-347 (BUG-350) | `sum += 1` after an `if` join in a function with a variable-length array updated a stale frame slot | [tbug350.c](tests/tbug350.c) |
| Found reviewing BUG-347 (BUG-349) | With `-gline`, block variables could get the debug location of another variable when the address of an earlier one is taken | [test_debug_block_locations.py](scripts/tests/test_debug_block_locations.py) |
| Found reviewing constant `sizeof` (BUG-308) | `sizeof ++c` and `sizeof --c` gave the size after promotion | [tsizupd.c](tests/tsizupd.c) |
| Found reviewing BUG-316 and BUG-338 (BUG-336, BUG-348) | A difference of pointers read through a pointer to an array, or stepped from a subscripted row, was divided by the wrong size | [tptrdif2.c](tests/tptrdif2.c) |
| Found reviewing BUG-337 (BUG-340) | A subscript of a row behind a comma (`(0, *r)[1]`) stepped by a row | [tcomrow.c](tests/tcomrow.c) |
| Testing operand types (BUG-358) | `p += k` and `p -= k` with a 32-bit `k` were rejected | [tptrlstp.c](tests/tptrlstp.c) |
| Testing operand types (BUG-359) | A comma expression with a `float` result was rejected as an operand, a condition of `&&` or an assigned value (`i = (a, f)`) | [tfltcom.c](tests/tfltcom.c) |
| Review of the operand types (BUG-360) | An inlined call kept the type of the returned expression: `static inline unsigned char low(int a) { return a; }` gave 300 for `low(300)` | [tinlret.c](tests/tinlret.c) |
| Testing BUG-360 (BUG-361) | A call through a file-scope array of function pointers without a length (`int (*ops[])(int) = { f, g };`) was rejected as an unsupported expression | [tfptab.c](tests/tfptab.c) |
| Review of the operand types (BUG-363) | A compound assignment of a `float` to a bit-field used the bits of the field as a `float`: `g.b += h` gave 7 for 75 + 7.0 | [tbitflt.c](tests/tbitflt.c) |
| Review of the M2 removal (BUG-364) | A pointer parameter tested twice could stop the compiler: "restored MIR failed verification" | [tnormobj.c](tests/tnormobj.c) |
| Review of the M2 removal (BUG-365) | `return p;` of a pointer in a function of type `_Bool` was rejected | [tboolptr.c](tests/tboolptr.c) |
| Comparing look-aheads (BUG-373) | An `int` array was narrowed to bytes when its values are a constant that the block declares after it, `enum { K = 1000 };`, and an outer constant `K` fits in a byte | [tnarenum.c](tests/tnarenum.c) |
| Comparing look-aheads (BUG-374) | A `register int` or an `int` array was narrowed to bytes although its values come from a name set outside the analysed text: `int e = 700;`, `int16_t *p = buf;` read as `p[1]`, a block `static`, or an enumerator over 255 | [tnarinit.c](tests/tnarinit.c) |
| Reviewing look-aheads (BUG-378) | A constant stored to a byte of a local array and read again in a function with a loop was taken from a stack slot that nothing writes: `a[2] = 9; return a[2] * 10 + a[2];` | [tcstbyte.c](tests/tcstbyte.c) |
| Reviewing BUG-374 (BUG-375) | A `register int` or an `int` array was narrowed to bytes although a write did not fit: the proof skipped writes in a `do`, a `switch`, after a label or inside an expression, kept what it knew of a name across loops and branches, and trusted the size of the other names | [tnarflow.c](tests/tnarflow.c), [tnaralia.c](tests/tnaralia.c) |
| Reviewing BUG-374 (BUG-379) | A `register int` that takes the value of a block `extern` defined later in the file stopped the compiler with "function has more locals than its frame scan counted" | [tlateext.c](tests/tlateext.c) |
| Reviewing BUG-374 (BUG-376) | An array kept in bytes lost a carry of `a[i]++` or of `a[i] += k` in an expression | [tnarelem.c](tests/tnarelem.c) |
| Design of the type table (BUG-381) | The 256th struct of a program had size 0, because a type holds the struct number in eight bits | [too-many-structs.c](tests/diagnostics/too-many-structs.c), [tstru255.c](tests/tstru255.c) |
| Testing declaration lists (BUG-368, BUG-369) | At file scope every declarator after a pointer was a pointer too, and one after a function pointer took the array type of its parameters; `row (*p)[2]` of an array typedef was rejected | [tgdeclst.c](tests/tgdeclst.c), [tfpdecl.c](tests/tfpdecl.c), [tdeclist.c](tests/tdeclist.c) |
| Reviewing the typed rows (BUG-386) | A pointer whose only value is `*&n` of an array read an address instead of the first element (`int *p = *&n; *p`), also as the argument of an inlined function | [tarrderf.c](tests/tarrderf.c) |
| Reviewing the typed rows (BUG-387) | dccpeep kept a global that is tested three times in a row in BC, although BC held a string address that was still needed | [tbccache.c](tests/tbccache.c), [tbcfree.c](tests/tbcfree.c) |
| Reviewing the typed rows (BUG-384, BUG-385) | A row of structs passed to a function without a prototype passed the struct, and an inlined function read the wrong element of a row of pointers | [trowdeep.c](tests/trowdeep.c) |
| Reviewing the typed rows | An inlined call with a row parameter broke other inlined calls that used the same argument slot, an inlined `T *` parameter read a `void *` argument as bytes, a second step from a row of pointers (`tt[0] + n - 1`) had the size of what the pointers point to, and a cast to `T (**)[N]` lost its row | [trowslot.c](tests/trowslot.c) |
| Reviewing BUG-387 (BUG-389) | `strcpy(d, c ? s : t)`, and other calls with arguments in registers, read a random address in a function of 50 to 96 blocks | [tcondarg.c](tests/tcondarg.c) |
| Reviewing BUG-386 | `int *p = (int *)&n;` of an array, `*(p = &n)`, and `*&` of a compound literal or a variable-length array read an address instead of the element | [tarrcast.c](tests/tarrcast.c) |
| Fixing BUG-317 (BUG-323) | A type code holds two pointer levels, so below a `char ***` a step, a subscript, a read and `sizeof` counted a level too few, and `***q` was rejected | [tptrlev.c](tests/tptrlev.c), [tptrdeep.c](tests/tptrdeep.c), [tptrinc.c](tests/tptrinc.c) |
| Fixing BUG-316 (BUG-322) | `*q` of a `void **` was taken for a `char`: rejected in a comparison or a condition, and `sizeof *q` was 1 | [tvoidpp.c](tests/tvoidpp.c) |
| Reviewing the typed rows (BUG-391) | A step from a pointer minus a call, `(p - f()) + 2`, moved by bytes | [tptrsub.c](tests/tptrsub.c) |
| Fixing the conditions of BUG-323 (BUG-392) | A pointer from a sum, a cast, a step or a `?:` was rejected as a condition: `if (p + 1)`, `(void *)p && k`, `while (p++)`, `if (p += n)` | [tptrtst.c](tests/tptrtst.c) |
| Reviewing BUG-392 (BUG-393) | Below a pointer to a pointer to a function pointer `F **w`, a step moved by the size of what the function returns or was rejected, and `(**w)(3)` called the wrong address | [tfpdeep.c](tests/tfpdeep.c) |
| Reviewing `sizeof` (BUG-317) | A call through `*` of an array of function pointers, or of a pointer to one, called the wrong address: `(*f)(5)`, `(*p++)(5)`. `(*w)[1](x)` had no prototype, and `(*&f)(x)` crashed | [tfparr.c](tests/tfparr.c) |
| Reviewing BUG-323 (BUG-394) | The value of `=`, `+=` or `-=` to an element, a member or `*x` was not a pointer: `if ((*x = q) == 0)` and `if (x[1] += k)` were rejected | [tptrasg.c](tests/tptrasg.c) |
| Reviewing BUG-394 (BUG-396) | dccpeep deleted initialising stores of a local array when an unused struct, union or array local came before it: the bytes of the unused local go to the array, but dcc still listed it there as an object that no pointer reaches | [tunusloc.c](tests/tunusloc.c) |
| Fixing BUG-396 (BUG-399) | dccpeep deleted stores to the first word of a struct parameter that is read through a pointer into its middle, when no pointer reaches the parameter before it: the listed range of a parameter is a word longer than the parameter | [tunusloc.c](tests/tunusloc.c) |
| Known-bug reproducers (BUG-316, BUG-324) | `*t = &y;` of an array of struct pointers was taken for a struct copy; `(t[1] = &y)->b` was rejected | [tptrasg.c](tests/tptrasg.c) |
| Fixing BUG-396 (BUG-397) | `*v` of a variable-length array of pointers gave the address of the first element, not the element | [tvlaptr.c](tests/tvlaptr.c) |
| Fixing BUG-396 (BUG-398) | A member of the struct returned by a function called as `(f)()` stopped the compiler with an internal error | [tcallpar.c](tests/tcallpar.c) |
| Reviewing BUG-398 (BUG-401) | `f(x).m` in a `static inline` function read a struct result that had no place in the frame of the caller | [tinlsret.c](tests/tinlsret.c) |
| Fixing BUG-396 (BUG-400) | With `-gline` a program whose array initialisers became one copy loop lost the `;@dcc-var` records of its locals, and dcc-debug-host refused to load it | [test_line_debug.py](scripts/tests/test_line_debug.py) |
| Fixing BUG-326 (BUG-332) | Rows of a two-dimensional variable-length array: `&v[2] - v` counted elements, `*(v[1] + 2)` read the wrong element, and `**m` of an array of pointers gave the address of the row | [tvlarow.c](tests/tvlarow.c), [tvlaadr.c](tests/tvlaadr.c) |
| Reviewing BUG-332 (BUG-402) | `++*(c ? &a : &b);` changed nothing: the address that a `?:` chooses had no slot | [tincsel.c](tests/tincsel.c) |
| Reviewing BUG-332 (BUG-403) | `*(int *)(p = v + 2)` read the wrong address when the cast changed nothing | [tasgcst.c](tests/tasgcst.c) |
| Reviewing BUG-332 (BUG-404) | A negative difference of byte pointers behind `?:` was widened to `long` as an unsigned number (fixed with BUG-332) | [tdifsel.c](tests/tdifsel.c) |
| Reviewing BUG-332 (BUG-408) | `Row v[n]` of an array typedef got `n` elements, not `n` rows, and overwrote its neighbours; `v[1][0]` was rejected | [tvlatyd.c](tests/tvlatyd.c) |
| Reviewing BUG-332 (BUG-409) | `Fn (*p)` of a function pointer type lost the parameters and the result of Fn: `(*p)(5)` was rejected, and `long` arguments and results were wrong | [tfptyp.c](tests/tfptyp.c) |
| Fixing BUG-317 (BUG-330) | A call through a pointer to an array of function pointers (`(*r)[1](3)`) had no prototype: 32-bit results and `float` arguments were wrong (fixed with BUG-409) | [tfptyp.c](tests/tfptyp.c) |
| Reviewing BUG-413 (BUG-414, BUG-298, BUG-372) | An inlined `static inline` function did not convert its argument to the type of the parameter (`narrow(300)` with an `unsigned char` parameter tested 300), and one that ends in an `if`/`return` chain did not convert its result | [tinlconv.c](tests/tinlconv.c) |
| Reviewing BUG-415 (BUG-416) | A function that changes `n` read the rows of a parameter `p[][n]` with the new length: `n--; return p[1][0];` | [trowlen.c](tests/trowlen.c) |
| Reviewing BUG-416 (BUG-421) | The bound of a parameter of an inner prototype was evaluated at the entry of the function: `int f(int n) { int h(int n, int z[n += 5]); return n; }` returned `n + 5` | [trowin.c](tests/trowin.c) |
| Reviewing BUG-414 (BUG-417) | The result of an inlined function with `if`/`return` pairs was not converted to a byte: `_Bool b = f(7);` was 7 and `signed char c = f(300);` was 300 | [tinlres.c](tests/tinlres.c) |
| Reviewing BUG-414 (BUG-418) | `(x = 1, sizeof(int) + b)` with a negative `b` was widened to `long` as a signed value | [tinlres.c](tests/tinlres.c) |
| Reviewing BUG-414 (BUG-419) | A local of an inlined function was read with the type of an argument of an earlier call that had the same slot: an `unsigned` local lost its high byte | [tinlres.c](tests/tinlres.c) |
| Reviewing BUG-410 (BUG-415) | A step over a parameter `p[][n]` counted elements: `*p[1]`, `p + 1`, `p++`, `(*(p + 1))[2]`, `sizeof p[0]` were wrong or rejected. A parameter `R p[][n]` of an array typedef `R` read the wrong element and is now rejected | [tvlastep.c](tests/tvlastep.c) |
| Reviewing volatile pointers (BUG-413) | A `static inline` function that takes the address of its parameter (`inc(&n); return n;`) changed the variable of the caller, or stopped with `MIR emission is required` for an argument without an address | [tinladr.c](tests/tinladr.c) |
| Reviewing volatile accesses (BUG-410) | An inlined function with a parameter `p[][n]` read the wrong element: the row length was looked up in the caller | [tinlvrow.c](tests/tinlvrow.c) |
| Deriving the rows of a node from its type (BUG-431) | A pointer to an array of unknown length, `int (*p)[]`, stepped as a plain pointer: `**p` and `(*p)[i]` read the wrong value | [trowunk.c](tests/trowunk.c) |
| Deriving the rows of a node from its type (BUG-432) | The address of an array parameter `int p[][3]` lost its rows: `(*&p)[1][2]` and `(&p)[0][1][2]` were rejected | [trowunk.c](tests/trowunk.c) |
| Found reviewing BUG-431 (BUG-440) | A local or a parameter that points to an array of a typedef'd pointer to an array (`typedef int *(*R)[2]; R (*p)[3];`) was given the rows of the typedef too: `p[0][2][0][1]` read the wrong place and `(**p)[0][1][0]` was rejected | [trowtdp.c](tests/trowtdp.c), [trowtd2.c](tests/trowtd2.c) |
| Found reviewing BUG-440 (BUG-442) | A cast, `sizeof` or `offsetof` in an array bound replaced what was read of the declaration: in `T v[(int16_t)3]`, `sizeof v[1]` was the size of one element, and a parameter `int v[2 * sizeof(int (*)[3])]` had rows | [trowtd2.c](tests/trowtd2.c), [trowtd3.c](tests/trowtd3.c) |
| Found reviewing BUG-440 (BUG-443) | `typedef B *Q`, with `B` an array of `T **`, was taken for an array: `static Q v = &b;` and `v = &b` were rejected. In `typedef B *V[2]; V v;`, `v[1]` was read from the wrong place, as were the rows of a copy of a `Q *` in an inline function | [trowtd2.c](tests/trowtd2.c), [trowtd3.c](tests/trowtd3.c) |
| Found testing BUG-443 (BUG-449) | A local, a static local or a local `extern` of a typedef'd array without a length, `typedef int V[]; V v = { 1, 2, 3 };`, was rejected, or read the wrong place when its elements were pointers to arrays | [tbug449.c](tests/tbug449.c) |
| Found reviewing BUG-449 (BUG-451) | `T a[];` after a declaration with a length took the length away: `sizeof a` was wrong, and `int a[5]; int a[];` reserved no storage for the array | [tbug451.c](tests/tbug451.c) |
| Found reviewing BUG-347 (BUG-351) | `sizeof` of an element behind an array of pointers (`long *t[2]`: `sizeof t[1][0]`) gave the size of the pointer | [tbug351.c](tests/tbug351.c) |
| Found reviewing BUG-386 (BUG-390) | `sizeof` of a type name with a grouped declarator (`sizeof(char (*[3])[7])`, `sizeof(int (*[4])(int))`, `sizeof(int ([3]))`) gave the size of one pointer | [tbug390.c](tests/tbug390.c), [tsizety.c](tests/tsizety.c) |
| Found reviewing BUG-431 (BUG-439) | A struct member of more than four dimensions kept four of them: `sizeof s.a[1]` was wrong, and its elements and its braced initializer were rejected | [tsizety.c](tests/tsizety.c) |
| Found reviewing BUG-431 (BUG-445) | `sizeof *((I[2]){ g, g + 1 })[1]`, with `I` a typedef'd pointer to an array, was the size of one element, not of the row | [tbug445.c](tests/tbug445.c) |
| Found fixing BUG-317 (BUG-329) | `*g` of a function pointer, used as a value, read the code of the function (`h = *g;`) or was rejected | [tfnderef.c](tests/tfnderef.c) |
| Found fixing BUG-317 (BUG-331) | A cast `(int (**)(int))v` without a typedef lost its outer `*`, so a call through it went to the wrong address | [tfnderef.c](tests/tfnderef.c) |
| Found fixing BUG-317 (BUG-333) | Calls through `*` of a `?:` of addresses, `**&t` and `&**f` were rejected | [tfnderef.c](tests/tfnderef.c) |
| Found with typedefs of function types (BUG-366) | `Fn *table[]`, with `Fn` a typedef of a function type, stopped with "expected ';'" | [tfntypd.c](tests/tfntypd.c) |
| Found reviewing BUG-317 (BUG-395) | A call through `*` of a sum, a comma or a `?:` that holds the address of a function pointer, `(*(&f + k))(9)`, jumped to the wrong address | [tfnderef.c](tests/tfnderef.c) |
| Found reviewing BUG-431 (BUG-435) | `(*(*1[g])[1][0])(4)`, a call through a reversed subscript, jumped to the wrong address | [tfnderef.c](tests/tfnderef.c) |
| Found testing BUG-329 (BUG-450) | A `static inline` function that keeps its function pointer parameter in a local, `F l = g; return l(5);`, did not assemble, and passed `*l[1]` on as the code of the function | [tfnderef.c](tests/tfnderef.c) |
| Found testing BUG-329 (BUG-452) | The name of a function that returns a struct, as an argument that no prototype describes, was passed as a struct: `g(f)` with a K&R `g`, or past the `...` | [tfnargs.c](tests/tfnargs.c) |
| Found testing BUG-329 (BUG-453) | `int (*(*p)(int))[3]` was read as an array of three pointers, or refused | [tfnargs.c](tests/tfnargs.c) |
| Found reviewing BUG-366 (BUG-455) | `T *a[] = { ... }; extern T *a[];` forgot the length that the initializer gave | [tfnrev.c](tests/tfnrev.c) |
| Reviewing BUG-426 (BUG-428) | In a function like `ashot` of `wumpus.c` an arrow that misses ended in the branch of a hit: a kernel jumped to a label of another function | [test_kernel_labels.py](scripts/tests/test_kernel_labels.py) |
| Reviewing BUG-426 (BUG-429) | dccpeep dropped the argument of a `__fastcall` function called behind a test, `if (a < 2) return f(a);`: the liveness ignored a conditional jump out of the function | [test_dccpeep_live_bool.py](scripts/tests/test_dccpeep_live_bool.py) |
| Reviewing z80-combine (BUG-426) | dccpeep dropped a Boolean constant that only the jump target of its test reads: an inlined function returned whatever HL held | [tcnstjmp.c](tests/tcnstjmp.c) |
| Reviewing z80-combine (BUG-420) | dccpeep dropped the read of a volatile word whose value is not used: `int a = v; a = k;` | [test_volatile_globals.py](scripts/tests/test_volatile_globals.py) |
| Reviewing z80-combine (BUG-407) | An inlined `static inline` parameter, a parameter `volatile T p[]` and the value of `p = &g` forgot that they point to volatile, so repeated reads could be joined | [test_volatile_globals.py](scripts/tests/test_volatile_globals.py) |
| Counting omitted array lengths (BUG-307) | A cast of an array row was rejected as an argument, in a sum, in a comparison and in a subscript | [tcastrow.c](tests/tcastrow.c) |
| Testing three pointer levels (BUG-388) | `*s.z[i]` of a member array of `char **` or `int **` read one character or was rejected | [tmemptr.c](tests/tmemptr.c) |
| Reviewing the type table (BUG-383) | `f(*p++)` of a global pointer could pass what the pointer reads after the step | [tptrstep.c](tests/tptrstep.c) |
| Reviewing the typed rows (BUG-198, BUG-370) | An object of a typedef of a pointer to an array was taken for an array or stepped by elements | [trowdecl.c](tests/trowdecl.c) |
| Reviewing BUG-381 (BUG-382) | A parameter declared as an array of an array typedef, `A z[2]`, was read as a pointer to a pointer | [trowdecl.c](tests/trowdecl.c) |
| Row sizes (BUG-318) | `sizeof` of `*` of a member or result that points to an array gave the size of an element | [tszrow.c](tests/tszrow.c) |
| Reviewing the typed rows (BUG-277, BUG-337, BUG-355, BUG-356, BUG-367) | A pointer to a row lost it behind another pointer, in an array or in an array parameter: steps, subscripts and `sizeof` were wrong or rejected | [tptrrow.c](tests/tptrrow.c) |
| Reviewing BUG-370 | `(*s.v)->x` of a member that points to an array of structs read through a wild address, and a member that points to an array of pointers lost a pointer level | [trowmem.c](tests/trowmem.c) |
| Reviewing BUG-369 (BUG-284, BUG-371) | A step of a cast to a row pointer, of a function pointer's result or of an old-style parameter counted elements | [trowcast.c](tests/trowcast.c) |
| Reviewing the typed rows (BUG-280) | An address constant that steps over rows counted elements in braces, through a cast or for a member | [trowinit.c](tests/trowinit.c) |
| Reviewing BUG-296 and `sizeof` (BUG-299, BUG-328) | An inlined function lost the rows of its parameters | [trowinl.c](tests/trowinl.c) |
| AST-binding fuzzing (s4ex11) | `(k ? p->v : la)[i]` with an array `la` of a nested block read the wrong element | [tcondarr.c](tests/tcondarr.c) |
| Testing the volatile slots | A local function pointer named like a function was ignored: a `static inline` function was expanded instead of the call through the pointer, and struct results were rejected | [tfphide.c](tests/tfphide.c) |
| Hunt review of the typed stores | dccpeep removed a frame store that a pointer still read when the address was formed later in a loop or the read was a block copy, and all but the last of several stores to a `volatile` local, and merged two reads of one | [tframeal.c](tests/tframeal.c), [test_dccpeep_dead_stores.py](scripts/tests/test_dccpeep_dead_stores.py) |
| Aliasing fuzzing of the typed stores | dccpeep replaced `ld de,1..3` and `add hl,de` by `inc hl` although D or E was read later | [test_dccpeep_word_return.py](scripts/tests/test_dccpeep_word_return.py) |
| Sanitizers on the typed stores | The type lookups of an argument read past the prototype table for a function with more than 16 parameters | the sanitizer sweep |
| Known-bug reproducers (BUG-275, BUG-177) | A function pointer or a row pointer (`int16_t (*q)[3]`) declared in a nested block without a typedef had no type: a `float` result was taken for an `int`, a struct result was rejected, and `q[1][2]` read the wrong storage | [tbug275.c](tests/tbug275.c), [tbug177.c](tests/tbug177.c), [tnestfp.c](tests/tnestfp.c) |
| Known-bug reproducer (BUG-197) | A local array read through a pointer declared in a nested block was stored as bytes while the pointer read words | [tbug197.c](tests/tbug197.c) |
| Known-bug reproducers (BUG-170, BUG-199, BUG-273, BUG-176) | Rows of multi-dimensional arrays: `*s.m`, `**rp`, `(*rp)[k]` after `rp++` and `&m[2] - &m[0]` gave a wrong value; `(k, m[1])[2]`, `(rp + 1)[0][1]` and differences of rows were rejected in some places | [tbug170.c](tests/tbug170.c), [tbug199.c](tests/tbug199.c), [tbug273.c](tests/tbug273.c), [tbug176.c](tests/tbug176.c), [trowstp.c](tests/trowstp.c) |
| Known-bug reproducer (BUG-276) | A `static inline` function that calls its function-pointer parameter stopped with "MIR emission is required" | [tbug276.c](tests/tbug276.c), [tinlfpp.c](tests/tinlfpp.c) |
| Known-bug reproducers (BUG-195, BUG-206) | A `static` with an initializer after a nested block or `case` that declares a `static` struct or array was rejected | [tbug195.c](tests/tbug195.c), [tbug206.c](tests/tbug206.c) |
| Known-bug reproducer (BUG-208) | A for-init object declared together with an enum did not hide a file-scope enumerator of the same name | [tbug208.c](tests/tbug208.c) |
| Known-bug reproducer (BUG-272) | A function declared in a nested block did not hide a local object of the same name | [tbug272.c](tests/tbug272.c) |
| Known-bug reproducer (BUG-278) | The support check replayed declarations and left their stores behind: an array's initializer overwrote the volatile variable it hides | [tbug278.c](tests/tbug278.c) |
| Known-bug reproducer (BUG-279) | `*(v + i)` of a VLA that hides a VLA of another element type scaled by the outer element | [tbug279.c](tests/tbug279.c) |
| AST coverage S5a | `int *s = va_arg(ap, int *);` in a loop body ran at the start of the function | [tvaloop.c](tests/tvaloop.c) |
| AST coverage S5a | A struct inside the array bound of a member overwrote that member, and a pointer to a tag that the same block defines later was rejected | [ttagbind.c](tests/ttagbind.c) |
| AST coverage S5a | `(k ? 0 : p)[1][2]` and `(*p++)[1].c` of rows were rejected | [trowcond.c](tests/trowcond.c) |
| Report on cba31f73 | `uint8_t < sizeof(arr) - 1` in a nested block became a 16-bit signed compare: right, but slower and larger | [tbytcmp.c](tests/tbytcmp.c) |
| Review of the typed rows | A nested row pointer or array that hides one of another element type was read, stored or stepped with the outer type | [trowhid.c](tests/trowhid.c) |
| Review of the typed rows | A global row pointer initialized with `a + 1` pointed to the next element, `(*p++)[0] = v` lost the step, and the rows of `(k ? p : q)[1]` and `(p += 2)[1]` had the wrong size | [trowtgt.c](tests/trowtgt.c) |
| Review of the typed rows | A pointer plus a known 32-bit offset (`int32_t o = 2; *(p + o)`) read another address | [tlongofs.c](tests/tlongofs.c) |
| Review of the typed rows | A chained assignment in the initializer of a nested declaration did not count as a write to the outer array | [tchninit.c](tests/tchninit.c) |
| Hunt review of the declared types | dccpeep folded the sign extension of a constant word although the A register it set was still read, so the high half of a later `long` sum was wrong | [tpeepsxt.c](tests/tpeepsxt.c) |
| Known-bug reproducer (BUG-285) | A function that matched an exact kernel printed a literal `x` or `o` for `%x` or `%o`; a kernel without the installs now gets them at entry | [tbug285.c](tests/tbug285.c) |
| Known-bug reproducer (BUG-287) | A function that matched an exact kernel could call plain `printf` for a `%ld` or `%f` and print a literal `ld` or `f`; its calls now use the entry the formats need | [tbug287.c](tests/tbug287.c) |

For BUG-096 through BUG-099, all reported seeds passed seven compiler
configurations. The wider campaigns found zero mismatches across 602 seeds,
and both strict regression suites passed with no performance regressions.

## Performance follow-up

### Slow compile of a function with many address-taken arrays

The time dcc takes for one function grows much faster than the number of local
arrays whose address is passed on: 0.06 s for 50 arrays, 0.34 s for 100 and
3.2 s for 200 (2026-12-28), almost ten times for the last doubling. The output
is correct. The cause is not known yet; profile dcc first. This prints a test
program for `n` arrays:

```sh
python3 - 200 > slow.c <<'EOF'
import sys
n = int(sys.argv[1])
print('void f(int *p) { *p += 1; }\nint main(void)\n{')
for i in range(n): print(f'    int a{i}[2];')
for i in range(n): print(f'    a{i}[0] = {i}; f(a{i});')
print('    return ' + ' + '.join(f'a{i}[0]' for i in range(n)) + ';\n}')
EOF
time ./dcc slow.c -o slow.mac
```

### Regional emitter on `a1`

The 2026-11-26 measurement for `a1` showed that forcing the regional
emitter produced correct output and used roughly six times the default cycle
count. The default also produced smaller executables in both peephole modes.

```sh
DCC_MIR_PREFER_REGIONAL=1 python3 scripts/runall.py --apps a1 --mode full
```

## BUG-162

At file scope an omitted-extent array that designators make larger than the
16-bit address space is not diagnosed (`DCC-E0605` is reported for the local
form). Reproducer: [bug162.c](tests/known-bugs/bug162.c).

```c
int16_t a[][1000] = { [100][0] = 1 };
```

## BUG-163

Initializers that follow a designated array-member element are rejected with
`DCC-E1103 expected '}'`, locally and at file scope, for one- and
multi-dimensional members: C continues with the next element of the member.
A brace around the member works. Reproducer: [bug163.c](tests/known-bugs/bug163.c).

```c
struct T t = { .m[1] = 3, 4, .k = 9 };   /* m[2] is 4 */
```

## BUG-165

In a function-scope non-static array of structs, an initializer that follows a
designator naming a member (`[0][1].a = 1, 2`) starts the next struct instead of
continuing with the next member, so the `2` lands in the following element. The
one- and two-dimensional forms are both wrong; file-scope and static arrays are
correct. Reproducer: [bug165.c](tests/known-bugs/bug165.c).

```c
struct P u[2][2] = { [0][1].a = 1, 2, 3, 4 };   /* u[0][1] is {1, 0}, u[1][0] is {2, 3} */
```

## BUG-200

A variable length array whose bound names a parameter or local that hides a
file-scope enumeration constant (`enum { n = 3 };` then `int a[n]` in a function
with a parameter `n`) is rejected with DCC-E0401 "constant integer expression
expected". The compiler before the BUG-191 fix sized the array
silently from the enumerator and miscompiled it at run time (3 elements for a
bound of 7). Found reviewing the enumeration-hiding fix. Reproducer:
[bug200.c](tests/known-bugs/bug200.c).

```c
enum { n = 3 };
static int t(int n) { int a[n]; ... }   /* DCC-E0401 */
```

## BUG-274

A call to a prototyped function with more than 16 parameters stops with "MIR
emission is required", because a prototype keeps the types of 16. C99 asks for
127. Found by the sanitizer sweep of the typed stores. Reproducer:
[bug274.c](tests/known-bugs/bug274.c).

## BUG-281

A block's `extern int inc(int);` may hide an object only for a call. Using the
function as a value (`p = inc;`, `(*inc)(1)`) is rejected, because MIR names
both alike. So is every use when it hides a pointer of an outer block, or an
object there with a function of the printf family. Two cases are silently wrong:
the initializer of a later declaration (`int (*q)(int) = inc;`) reads the
object, and a `long`, `float` or struct result is wrong when the function hides
an object of an outer block (a `long` is cut to 16 bits). Found reviewing the block bindings. Reproducer:
[bug281.c](tests/known-bugs/bug281.c).

## BUG-282

A storage class after the type (`int typedef T;`) is rejected, at file scope and
in a block. Found reviewing the block bindings. Reproducer:
[bug282.c](tests/known-bugs/bug282.c).

## BUG-283

A declaration that uses a struct defined inside `sizeof` in the initializer of an
earlier one (`int x = sizeof(struct M { int a; }); struct M m;`) is rejected: the
frame scan skips initializers, so it does not know the size. Found reviewing the
block bindings. Reproducer: [bug283.c](tests/known-bugs/bug283.c).

## BUG-286

About 25 exact kernels assume that some string literals of the function are the
same text, and print one of them for the others. A program shaped exactly like
tests/tsnprtf.c, tfpcall.c, trwold.c, tdirpat.c, tfopenw.c, tbdos.c, tctrlz.c or
parts of the interpreters (cint, cobint, forint) but with other texts prints the
wrong text. The kernel for `run` of tests/pint.c leaves out the message for a bad
opcode. Each matcher has to compare the literals. Found testing BUG-285.
Reproducer: [bug286.c](tests/known-bugs/bug286.c).

## BUG-292

An enumeration defined inside a `sizeof` operand, in a function that has nested
blocks too, stops the compiler with "function has more locals than its frame
scan counted". Found reviewing BUG-290.
Reproducer: [bug292.c](tests/known-bugs/bug292.c).

## BUG-293

The bound of a variable-length array may name an outer object of the array's own
name (`int s = n; { int s[s]; }`). The array gets the wrong size when the outer
object is a local, and is rejected (DCC-E1002) when it is a global. Found
reviewing BUG-290. Reproducer: [bug293.c](tests/known-bugs/bug293.c).

## BUG-302

A string in parentheses that initializes a character array in a `static` struct
is rejected (`static struct N n = { ("abc"), 5 };`). gcc and clang accept it.
Found reviewing BUG-295.
Reproducer: [bug302.c](tests/known-bugs/bug302.c).

## BUG-306

A wide string does not initialize an array: every element gets the address of a
string (`wchar_t r[2][3] = { L"de", L"f" };`, also `wchar_t w[] = L"abc"`), and a
`static` array without braces is rejected. Found counting omitted array lengths.
Reproducer: [bug306.c](tests/known-bugs/bug306.c).

## BUG-315

In a constant expression a postfix operator after a compound literal is
rejected (`int8_t c[sizeof (struct A){ { 1 } }.a];`). Found reviewing `sizeof`.
Reproducer: [bug315.c](tests/known-bugs/bug315.c).

## BUG-325

Three declarators with function pointers are rejected: a pointer to one
(`int (**q)(int)`), a two-dimensional array and a variable-length array. A
typedef of the function pointer avoids the first and the last. Found fixing
BUG-317. Reproducer: [bug325.c](tests/known-bugs/bug325.c).

## BUG-335

A run-time bound that measures the array it hides (`char x[3]; { char x[n + sizeof x]; }`)
counts that array as empty. Found reviewing `sizeof`. Reproducer:
[bug335.c](tests/known-bugs/bug335.c).

## BUG-352

The bound of a pointer to an array that measures a member of the struct variable that the
pointer hides (`struct G s; { int8_t (*s)[sizeof s.b]; }`) is rejected (DCC-E1001). Found
reviewing BUG-347. Reproducer: [bug352.c](tests/known-bugs/bug352.c).

## BUG-353

In a nested block, the bound of a pointer to an array that measures an earlier declarator of
the same declaration (`int8_t c[8], (*p)[sizeof c];`) is rejected (DCC-E0201). Found
reviewing BUG-347. Reproducer: [bug353.c](tests/known-bugs/bug353.c).

## BUG-354

A parameter of a function declared in a block may not measure an earlier parameter
(`int8_t f1(int16_t a, char b[sizeof a]);`): it is rejected (DCC-E0201). The same prototype
at file scope is accepted. Found reviewing BUG-347. Reproducer: [bug354.c](tests/known-bugs/bug354.c).

## BUG-357

A function that declares an array of pointers to arrays and then a variable-length array
stops the compiler with an internal error (`more locals than its frame scan counted`).
If the array of pointers has an initializer, the program compiles, but the array gets two
bytes and its other elements overwrite the saved IX. Found reviewing `sizeof`. Reproducer:
[bug357.c](tests/known-bugs/bug357.c).

## BUG-362

A two-dimensional array of function pointers (`int (*grid[2][2])(int)`) stops
with "identifier expected". The declarator of a function pointer reads one array
length. A typedef of the function pointer works.

Reproducer: [bug362.c](tests/known-bugs/bug362.c)

## BUG-377

The initializer of a `const` local that names a variable takes the value of an
outer enumerator which that variable hides. Without `const` the value is right.
Found reviewing BUG-374. Reproducer: [bug377.c](tests/known-bugs/bug377.c).

## BUG-380

The counter of a `for` loop is kept in a byte although a `goto` from behind the
loop enters it again after the last step, or a compound literal in the loop writes
the counter or takes its address (`narrow_for_counter_is_byte_safe`). Found
reviewing BUG-375. Reproducer: [bug380.c](tests/known-bugs/bug380.c).

## BUG-405

Nested members of struct results, `f(f(f(k).m).m).m`, take four times as long to
compile for each level: 12 levels take about 4 seconds, 14 more than 40. Found
reviewing BUG-398.

## BUG-406

`dcc -gline tests/tcapblk.c` writes about 14 million `;@dcc-loc` records (536 MB) in
25 seconds. The code is right. dccpeep takes more than 280 seconds to read them. Found
proving BUG-332.

## BUG-411

A `long` constant as the offset of a pointer (`*(q + 1L)`, `v[1L][1]`) is rejected with
DCC-E1002. A `long` variable works. Found reviewing BUG-332. Reproducer:
[bug411.c](tests/known-bugs/bug411.c).

## BUG-412

A local whose name is in parentheses (`int (x);`) is rejected with DCC-E1104. `int (*x);`
and `int (x[3]);` work. With a typedef of a function pointer `Fn`, `Fn (m);`, `Fn (**q);` and
the member `Fn (m);` are rejected too. Found reviewing BUG-332. Reproducer:
[bug412.c](tests/known-bugs/bug412.c).

## BUG-422

A parameter `int p[][gn]` whose row length is a variable at file scope stops with
`MIR emission is required`. A length that is a parameter works. Found reviewing BUG-416.
Reproducer: [bug422.c](tests/known-bugs/bug422.c).

## BUG-423

An inlined `static inline` function does not evaluate the array bounds of its parameters:
`static inline int f(int n, int o[n++]) { return n; }` returns `n`. Found reviewing BUG-421.
Reproducer: [bug423.c](tests/known-bugs/bug423.c).

## BUG-424

A bound of a parameter that calls through an expression (`int o[tab[1](3)]`, `int o[(*fp)(2)]`)
is not evaluated; `int o[fp(3)]` is. Found reviewing BUG-421. Reproducer:
[bug424.c](tests/known-bugs/bug424.c).

## BUG-425

A bound of a parameter that starts with `*` (`int p[*&n]`) is taken for `[*]` and rejected.
Found reviewing BUG-421. Reproducer: [bug425.c](tests/known-bugs/bug425.c).

## BUG-427

dccpeep joins reads of a volatile global word: for `volatile int w;` the call
`f5(w, w, k, w, w, 2)` reads `w` once instead of four times. The global word cache in
`dccpeep.c` does not ask whether the symbol is volatile. No reproducer is kept, as
the output of a program does not show it. Found reviewing z80-combine.

## BUG-430

`dccpeep -Os` can make a function read its first argument from the wrong place. When the load of
the argument has become `call __la2` (`pass_larg_stubs`), `pass_unused_iy_save` sees no use of
the frame above IX and deletes `push iy`. The argument moves from IX+6 to IX+4, and `__la2` still
reads IX+6. The default `-Ot` is right. Found reviewing BUG-426. No small reproducer yet; the
known-bug runner does not use `-Os`.

## BUG-433

A parameter that is an array of rows of `void *` (`void *p[][3]`) steps its rows by three bytes instead
of six: `p[1][2]` reads the wrong pointer. An object `void *v[2][3]` works. Found deriving the rows of
a node from its type. Reproducer: [bug433.c](tests/known-bugs/bug433.c).

## BUG-434

A null pointer constant in `?:` loses the step of the other operand: `(z ? (void *)0 : m)[2][0]`
with `int16_t m[3][1]`, and `*((z ? (void *)0 : x) + 1)`, step by one byte. Found reviewing BUG-431.
Reproducer: [bug434.c](tests/known-bugs/bug434.c).

## BUG-436

`sizeof *&"abc"` gives the size of a pointer. `sizeof *(c ? p : &x)` with `int16_t (*p)[]` and
`int16_t x[3]` counts one element, because `?:` does not form the composite type. Found reviewing
BUG-431. Reproducer: [bug436.c](tests/known-bugs/bug436.c).

## BUG-437

A compound literal whose type name is a grouped declarator, `(char (*[3])[7]){ &a, &b, &c }`, is
rejected (DCC-E1104). Found testing `sizeof`. Reproducer: [bug437.c](tests/known-bugs/bug437.c).

## BUG-438

`sizeof(enum { A1, B1 })` in an expression of a function without nested blocks is rejected
(DCC-E1101); with nested blocks it is BUG-292. Found testing `sizeof`. Reproducer:
[bug438.c](tests/known-bugs/bug438.c).

## BUG-441

An element of an array of function pointers that `1[t]` selects is rejected, as a value and as a
callee (`(1[t])(4)`); so is `(**t)(5)` of the array. `(*1[t])(4)` and `(*t)(5)` are right. Found fixing
BUG-333. Reproducer: [bug441.c](tests/known-bugs/bug441.c).

## BUG-444

`*` of a compound literal with three dimensions steps over the wrong size: `p[1][2]` of
`p = *((const int8_t[1][2][3]){ ... })` reads outside the literal. Found reviewing BUG-431.
Reproducer: [bug444.c](tests/known-bugs/bug444.c).

## BUG-446

A pointer to an array of pointers to arrays, `int16_t (*(*v)[2])[2]`, is rejected (DCC-E1104). A
typedef of the inner pointer avoids it. Found reviewing BUG-431. Reproducer:
[bug446.c](tests/known-bugs/bug446.c).

## BUG-447

A value behind a compound literal of typedef'd pointers to arrays, `((I[2]){ g, g + 1 })[1][0][2]`,
is rejected (DCC-E1002); so is `(*(I){ g })[1]`. Found testing `sizeof`. Reproducer:
[bug447.c](tests/known-bugs/bug447.c).

## BUG-448

The type name of a compound literal puts the length of a typedef'd array before its own: `(T[2]){ ... }`
with `int16_t T[3]` gets the rows of `int16_t[3][2]`, and `(T[]){ ... }` loses a length. `sizeof` of its
rows is wrong and `((T[2]){ ... })[1][1]` is rejected. Found testing `sizeof`. Reproducer:
[bug448.c](tests/known-bugs/bug448.c).

## BUG-454

A `static inline` function that copies a parameter with three levels of `*` to a local reads
elements of the wrong width when it is expanded: `int8_t ***l = w; (**l)[2]` gives 2 bytes. Found
reviewing BUG-449. Reproducer: [bug454.c](tests/known-bugs/bug454.c).

## BUG-456

`L *l = f; return sizeof((*l)(3));` in a `static inline` function, with `L` a typedef of a pointer to a function that
returns `long`, gives 2. The size is right for the parameter itself, and in a function that is not expanded. Found when
reviewing BUG-450. Reproducer: [bug456.c](tests/known-bugs/bug456.c).

## Tracking new bugs

Use the [known-bug workflow](tests/known-bugs/README.md) to park a reproducer
with a host-proven baseline. Add a `## BUG-NNN` section before the regression
table and a row below so `scripts/bug-issue-body.py` can draft the issue. Link
the bug ID to its section and use `—` for an issue number that has yet to be assigned.

| Bug | Issue | Kind | Defect |
| --- | --- | --- | --- |
| [BUG-162](#bug-162) | — | missing diagnostic | An omitted-extent file-scope array larger than the address space is not diagnosed |
| [BUG-163](#bug-163) | — | compile error | An initializer that follows a designated array-member element (`.m[1] = 3, 4`) is rejected |
| [BUG-165](#bug-165) | — | wrong result | In a local array of structs an initializer after a designated member (`[0][1].a = 1, 2`) starts the next struct |
| [BUG-200](#bug-200) | — | compile error | A VLA bound naming a parameter or local that hides a file-scope enumeration constant is rejected with DCC-E0401 |
| [BUG-274](#bug-274) | — | compile error | A call to a prototyped function with more than 16 parameters stops with "MIR emission is required" |
| [BUG-281](#bug-281) | — | wrong result | A block's `extern` function that hides an object can only be called, and a later initializer still reads the object |
| [BUG-282](#bug-282) | — | compile error | `typedef` after the type name is rejected |
| [BUG-283](#bug-283) | — | compile error | A struct defined in `sizeof` in an initializer cannot be used by the next declaration |
| [BUG-286](#bug-286) | — | wrong result | A function that matches an exact kernel can print another of its string literals |
| [BUG-292](#bug-292) | — | compile error | An enumeration defined in a `sizeof` operand can stop the compiler with an internal error |
| [BUG-293](#bug-293) | — | wrong result | A variable-length array whose bound names an outer object of its own name gets the wrong size |
| [BUG-302](#bug-302) | — | compile error | A parenthesized string in a `static` initializer is rejected |
| [BUG-306](#bug-306) | — | wrong result | A wide string that initializes an array stores addresses instead of its characters |
| [BUG-315](#bug-315) | — | compile error | A member of a compound literal under `sizeof` in a constant expression is rejected |
| [BUG-325](#bug-325) | — | compile error | A pointer to a function pointer and two array forms of them cannot be declared without a typedef |
| [BUG-335](#bug-335) | — | wrong result | A run-time array bound that measures the array it hides counts it as empty |
| [BUG-352](#bug-352) | — | compile error | The bound of a pointer to an array cannot measure a member of the variable that the pointer hides |
| [BUG-353](#bug-353) | — | compile error | In a nested block the bound of a pointer to an array cannot measure an earlier declarator |
| [BUG-354](#bug-354) | — | compile error | A parameter of a block prototype cannot measure an earlier parameter |
| [BUG-357](#bug-357) | — | compile error | An array of pointers to arrays before a variable-length array stops the compiler with an internal error |
| [BUG-362](#bug-362) | — | compile error | A two-dimensional array of function pointers is rejected |
| [BUG-377](#bug-377) | — | wrong result | A `const` local takes the value of an enumerator that a variable hides |
| [BUG-380](#bug-380) | — | wrong result | A loop counter is kept in a byte although a `goto` or a compound literal takes it over 255 |
| [BUG-405](#bug-405) | — | compile time | Nested members of struct results take exponential time to compile |
| [BUG-406](#bug-406) | — | compile time | `-gline` writes millions of location records for `tcapblk.c` |
| [BUG-411](#bug-411) | — | compile error | A `long` constant as the offset of a pointer is rejected |
| [BUG-412](#bug-412) | — | compile error | A local whose name is in parentheses is rejected |
| [BUG-422](#bug-422) | — | compile error | A parameter `p[][gn]` with a row length at file scope stops with `MIR emission is required` |
| [BUG-423](#bug-423) | — | wrong result | An inlined function does not evaluate the array bounds of its parameters |
| [BUG-424](#bug-424) | — | wrong result | A parameter bound that calls through an expression is not evaluated |
| [BUG-425](#bug-425) | — | compile error | A parameter bound that starts with `*` is rejected |
| [BUG-427](#bug-427) | — | wrong result | dccpeep joins reads of a volatile global word |
| [BUG-430](#bug-430) | — | wrong result | `dccpeep -Os` deletes a save of IY although a shared stub reads the argument above it |
| [BUG-433](#bug-433) | — | wrong result | The rows of a parameter `void *p[][3]` are half as long as they should be |
| [BUG-434](#bug-434) | — | wrong result | A null pointer constant in `?:` loses the step of the other operand |
| [BUG-436](#bug-436) | — | wrong result | `sizeof` of `*&"abc"`, and of a `?:` between pointers to arrays, is wrong |
| [BUG-437](#bug-437) | — | compile error | A compound literal with a grouped declarator as its type name is rejected |
| [BUG-438](#bug-438) | — | compile error | `sizeof(enum { ... })` outside nested blocks is rejected |
| [BUG-441](#bug-441) | — | compile error | `1[t]` and `(**t)(5)` of an array of function pointers are rejected |
| [BUG-444](#bug-444) | — | wrong result | `*` of a compound literal with three dimensions reads the wrong place |
| [BUG-446](#bug-446) | — | compile error | `int16_t (*(*v)[2])[2]` is rejected |
| [BUG-447](#bug-447) | — | compile error | A value behind a compound literal of typedef'd pointers to arrays is rejected |
| [BUG-448](#bug-448) | — | wrong result | The rows of a compound literal `(T[2]){ ... }` with a typedef'd array `T` have the wrong length |
| [BUG-454](#bug-454) | — | wrong result | A copy of an `int8_t ***` parameter in an expanded `static inline` function reads the wrong width |
| [BUG-456](#bug-456) | — | wrong result | `sizeof` of a call through a local copy of a parameter in an expanded `static inline` function has the size of `int` |
