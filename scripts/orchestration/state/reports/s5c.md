# S5c: MIR finds block objects by declaration

Parent: 68d9087b (BUG-285 and BUG-287, merged with c5940d60). Final code commit: 9c0d2c3c.

An identifier in the MIR builder now has either a declaration id (an object of a nested block or a for-init) or the symbol
the parser found. No instruction carries the source name of a block object, so nothing has to be renamed or guessed later.

## Census, before and after
4261 compiles that build on all trees (`reports/ast-coverage-s5c/`). "Before" is S5a's census.

| | Start (B0) | S5a (before) | S5c (after) |
|---|---:|---:|---:|
| repair events | 3460453 | 217795 | 174613 |
| repair-free compiles | 273 (6.4%) | 1709 (40.1%) | 1712 (40.2%) |
| the same without the two M1 bookkeeping counters | | 2086 (49.0%) | 2112 (49.6%) |
| family A (names and types) | 2137159 | 51807 | 8628 |
| family M (MIR) | 779964 | 118299 | 118296 |
| family D (deferred) | 142015 | 47557 | 47557 |
| A1.hidden_sym | 40557 | 27127 | 1522 |
| A1.mir_ident_symbol_hidden | 59268 | 17217 | 0 (deleted) |
| A1.ident_hidden | 167496 | 2954 | 2954 |
| M1.alias_noted | 81149 | 81158 | 81158 |
| M1.alias_rewrite | 11180 | 11234 | 11231 |

**The number of repair-free compiles did not move, and will not until the M1 counters go.** What still fires:

- **M1.alias_noted, 81158 events in 2008 compiles: bookkeeping.** It notes the internal name of a renamed declaration in the
  alias list. About 25 exact kernels and every kernel view hash that list, so it must stay. Nothing looks a name up in it.
- **M1.alias_rewrite, 11231 events: the identity pass.** The counter compares the MIR before and after the phase. The phase
  used to rename by spelling; now it only replaces `#d<id>` by the internal name of that declaration. It was not moved or narrowed.
- **A1.hidden_sym (1522) and A1.ident_hidden (2954): trees that are thrown away.** The loop-counter narrowing probes and the
  captured body of an inline function are parsed without declaration ids. They never reach MIR.

## Repairs
| Repair | Result | Argument |
|---|---|---|
| M1 rewrite (`mir_rewrite_aliases`, its census, the shadow check) | deleted | It renamed instructions that carry a block object's source name. Lowering gives such an identifier `#d<id>` when its declaration was bound. A declaration is not bound only if it is a typedef, a static assertion or a tag alone, which declare no object, or if it has an error. `ast_bind_publish` stops the compiler if an object declaration without a binding is ever installed, so a mistake in this argument cannot give wrong code silently |
| A1 in MIR (`mir_ident_resolve`, `MIR_IDENT_*`, `mir_view_usable`, `mir_index_base_hidden`, `mir_index_pending_base_load`) | deleted | They read `hidden_sym`, the outer symbol of a name whose inner declaration was pending. In a tree that reaches MIR the parser asks for the declaration id first and looks up a symbol only without one, so `hidden_sym` is always NULL |
| Barrier flag of spans that define tags (`legacy_barrier`, `ast_bind_span_commit`) | deleted | The records of the span answer the same question exactly |
| `OM.long_name_skipped`, `bind_static_name_fits` | deleted | Names are no longer cut (BUG-288) |
| M11 (shared home), M1.object_rebind | kept | Not lookups by name. tests/tblkhome.c reaches M11 |

## Uses of a name in dcc_mir.c
| Use | Needs from the symbol | Now |
|---|---|---|
| `mir_ident_name` (10) | name of the instruction | `#d<id>`, or the bound symbol's name |
| `mir_ident_symbol` (12) | object, storage | the bound symbol; NULL for a block object, whose object is linked by id after the replay |
| `mir_ident_metadata_symbol` (25) | type, array and VLA shape | the bound record's view, or the bound symbol |
| `find_sym` (was 6, now 2) | storage and type of a MIR object for call safety and reuse of loads | looks up the internal name, which is unique |
| `find_local` (11) | is the scope of an object still open (4); the synthesized temporaries of an inlined call and its capture check (7) | internal or generated names; the capture check asks about spellings on purpose: would a name of the inline body be captured by the caller? |
| `find_global` (21) | prototype, type and array shape of callees and globals | instructions whose object is -1; a global has one name |
| `hidden_sym` (was 6), `resolve_local_rename` (was 1) | | gone |

## Functions that lost their form
| Function | Program | Why | Plan, done |
|---|---|---|---|
| main | tm1mu | the name on a folded `sizeof` is the internal one (`vals#__sl54_0`) | kernel view, 2 records |
| enumerate | mir-clobber/direnum3 | the same (`list#__sl135_0`) | kernel view, 2 records |
| enumerate | mir-clobber/direnum9 | the same | kernel view, 2 records |

The six records replace the six whose digests can no longer occur (125 records before and after). No kernel is lost in any of the
eight option sets.

## Output against the parent
11022 compiles, nine option sets (the eight and `-g`), all tests and 400 generated programs. Assembly, line tables and frame
layout are identical except for:

- tests/tblkfn.c: the parent calls a block function by the internal name of the object it hides (`call _two#b1#0`), which links only
  because the assembler ends the name at `#`. Now `call _two`.
- tests/tblkfdec.c: the external function `mul32` was taken for a static one and dropped as unused (BUG-294). Now it is emitted.
  The performance rows still hold.
- The reproducers of the fixed bugs.

dccpeep (BUG-291) changes one program of the tests, tbug291.c, and eight generated ones by at most three lines.

## Bugs
| Bug | Status |
|---|---|
| BUG-288 (new; includes BUG-207): names of 32 characters or more in nested blocks | fixed, tests/tlongnam.c |
| BUG-289 (new): a local named `stdin`, `stdout` or `stderr` was read as the stream constant | fixed, tests/tbug289.c |
| BUG-290 (new): an enumerator at the top of a function did not hide a global object, nor did one in a block after a declaration whose initializer names it | fixed, tests/tbug290.c |
| BUG-201: a block enumerator was not seen in the initializers of a nested block | fixed, tests/tbug201.c |
| BUG-291 (new): dccpeep dropped the load of a local when it turned a compare with a small constant into a byte test, though a later line read the register | fixed, tests/tbug291.c |
| BUG-294 (new): a function declared in a block of a `static` function was taken for a static one | fixed, tests/tblkext.c |
| The size of a member of an anonymous struct in a block that names a local was rejected | fixed, tests/tanonsz.c |
| BUG-292 (new): an enumeration defined in a `sizeof` operand stops the compiler | recorded |
| BUG-293 (new): a variable-length array whose bound names an outer object of its own name gets the wrong size | recorded |
| BUG-281: a block `extern` function that hides an object can only be called | **not fixed**. MIR gives a function-level object and a global function the same name. It needs a name of its own for the function, which breaks what matches callees by name; two attempts were blocked in review |

## Checks, all on 9c0d2c3c
The census, the compile-scaling run and the comparison of the lost kernels ran on 4176dca0. 9c0d2c3c only removes two unused variables from the
compiler (the generated machine code is the same) and brings the MIR host tests up to date.

| Check | Result |
|---|---|
| Full gate | PASS |
| Proof (`reports/s5c-proof.md`) | 7 of 7; fuzz BLK1 ok 181, BLK2 ok 188, FLT ok 118 + 2 invalid, FRONT ok 34; 0 performance rows changed, 7 added |
| Dead code | 102 (limit 103) |
| Sanitizers | 4816 compiles, no finding |
| Compile scaling | same as the parent for every shape |
| Kernels | none lost in the eight option sets; `test_kernel_prints.py` passes |
| MIR host tests | 7 of 7. The first prepush failed here: two tests still checked the deleted rename. The full gate does not run them |
| Review | four rounds: BLOCKING (two regressions), BLOCKING (dccpeep host time), NON-BLOCKING ONLY twice |

What the review found and what became of it: an anonymous struct in a speculatively parsed function reached the new internal error
(fixed); enumerators of a block typedef kept an old scope mark (fixed where an enumerator is registered); the first fix of BUG-291
rebuilt the liveness after every rewrite (replaced by a short local walk).

## Left open
- The local walk of BUG-291 gives up at a `__mulu` call and takes the `or a` before a `sbc` for a read of A, so some safe rewrites are
  skipped. No test program is affected.
- `A1.hidden_sym` and `A1.ident_hidden` go when narrowing and inlining stop parsing throwaway trees.

## What next
| If these stop firing | repair-free, M1 bookkeeping counted | not counted |
|---|---:|---:|
| (now) | 1712 (40.2%) | 2112 (49.6%) |
| deferred `sizeof` (D.sizeof, M3) | 1901 (44.6%) | 2390 (56.1%) |
| all of D, M3 and M6 | 2075 (48.7%) | 2970 (69.7%) |
| and M2 | 2112 (49.6%) | 3546 (83.2%) |

**Recommended: S6**, initializers and `sizeof` settled when the tree is built. The replayed declarations then only adopt what the bind
decided, which removes the reason for D, M3 and M6 and most of M2. S6 should also help with BUG-283 and BUG-292, which come from
reading a declaration again without its context. S5d (trial parses) is small and can go with it.
