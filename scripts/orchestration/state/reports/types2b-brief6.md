# Closing look at types2b: bb0abaf6

- Head: bb0abaf6 (`~/dcc-wt/tyf`). Parent: 2bb515a0 (`~/dcc-wt/tyo`). Read only: no edits, builds, runs or git writes there.
- Private built copies: `/dev/shm/types2b-review4/wt/tyo` and `wt/tyf` (already holds this build).
- New since b6615755: `git -C ~/dcc-wt/tyf diff b6615755 bb0abaf6 -- src` (three small hunks). Rules and limits: `types2b-brief.md`.

1. `ast_pointer_expr_type`, AST_ASSIGN: any left side that is a pointer lvalue. All callers now see such an assignment as a pointer.
2. `ast_assign_supported_uncached`: `x[i] += n` of a pointer element also with a used result.
3. `mir_lvalue_type`: `*t` of an array, or of an array member, has the element type (BUG-316).

Task: confirm finding 6 is gone and break these three: struct, row and VLA arrays, `*a = v` of every element type, `void *` and function pointer
lvalues, volatile, bit-fields next to pointers, inlined functions, casts, and code size and cycles of ordinary `*a = v` stores against main.
About 25 minutes. Add "Closing look: bb0abaf6" to `types2b-review4.md` and put the new verdict on its first line.
