# S4h: nested declarations and array rows typed when the AST is built (2026-12-28)

STATUS: LANDED on main as e99b5e1b (last code commit c6f3cfce). CI run 52295342295 is green on Ubuntu, Windows and macOS.

Branch `s4h` from 2f1c8bfc. Final code commit: c6f3cfce. Commits: `git log 2f1c8bfc..c6f3cfce`.

| Part | Result |
|---|---|
| Part 1 | Every declaration of a nested block is bound with its type; the sizing scan binds too |
| Part 2 | Rows are built as subscripts; element and member accesses are typed when lowered. All 58 forms of forms.txt match clang |
| Fixed and promoted | BUG-170, 176, 177, 197, 199, 273, 275, 276 (tbug*, tnestfp, trowstp, tinlfpp) |
| Left recorded | BUG-198: a typedef of a pointer to an array would have to carry the row size to locals, parameters, globals, members and casts. It is rejected, not wrong code. BUG-272: S5a. BUG-274: not touched |
| Performance | No existing row changed; 12 rows appended |

## Functions that lost their exact form

| Program | Function | Plan and result |
|---|---|---|
| tforsco | main | recorded kernel view; form kept |
| tgnarly | main | recorded kernel view; form kept |
| tptrlhs | touch_locals | recorded kernel view; form kept |
| tvla | vla_ptr2d_deref_chain, _while, _switch; vla_ptr3d_deref_chain, _do; vla_ptr10d_deref_chain | recorded kernel views; form kept |

Four stale records of tforsco and tgnarly were removed. 139 records in total.

## Census at c6f3cfce

Totals cover the 4261 compiles that all three trees share (B0, S4g, S4h).

| | S4g | S4h |
|---|---:|---:|
| all repair events | 801911 | 542280 (-32%) |
| repair-free compiles | 1011 (23.7%) | 1706 (40.0%) |

Counters cover the 4377 compiles that S4g and S4h share, so they are a little above the baseline numbers of the plan.

| | S4g | S4h |
|---|---:|---:|
| A2.base_unresolved | 84753 | 279 |
| A1.ident_hidden | 94836 | 3693 |
| A1.mir_ident_symbol_hidden | 39048 | 18141 |
| A5.ident_type_int | 17653 | 5056 |
| M5.array_subscript | 21279 | 0 |
| M5.index_address | 9261 | 0 |
| M5.pointer_offset_scaling | 2415 | 45 |
| M5.index_stride | 36 | 33 |
| M4.infer_pointee | 9885 | 48 |
| M3.register | 4668 | 24 |
| M3.resolve | 4668 | 24 |
| M2.retype_untyped | 1576 | 3 |
| M2.retype_load | 1059 | 1059 |
| M2.retype_store | 867 | 867 |
| M2.retype_address | 69 | 69 |
| M6.scoped_types | 921 | 93 |
| M6.binary_types | 12312 | 11796 |

## What still fires
- P1, P2, P3, M11, M1 and A1.hidden_sym did not move: they are S5a's.
- M2.retype_load, store and address did not move either. S4h did not reach them.
- A5: on the tests, all of it comes from trees that are built to look ahead (inline bodies, the narrowing scan), none from a tree that is lowered.
- mir_repair_array_subscript stays although its count is 3: a declaration the binder gives up on (a typedef mixed with a tag) can still reach it. No repair was deleted in S4h.

## Review 1, at e51e5478: BLOCKING, all fixed

| Finding | Fix |
|---|---|
| A split row sum added its step twice | ca325b6d, trowtgt |
| A nested array or row pointer that hides an outer one of another element type used the outer type (2 findings) | 66326bee, trowhid |
| Differences and stores through rows that the parent accepted were rejected | ca325b6d, trowtgt |
| Rows of a conditional had the wrong size | ca325b6d, trowtgt |
| Older: a pointer plus a known 32-bit offset read another address | a7543259, tlongofs |
| Older: a chained assignment in an initializer was not seen as a write | b3fc8d89, tchninit |
| Older: `sizeof(1[a])`, `(*p++)[0] = v`, global row pointers initialized with `a + 1` | ca325b6d, trowtgt |

Older bugs recorded: BUG-277 (row pointers stored in a member, static local or array step by elements; needs the row in FieldDef and the declarator, a change of its own), BUG-278 (the block probe leaves its stores behind; S5a), BUG-279 (a VLA that hides a VLA).

## Review 2: open findings, none new in S4h

To be fixed first in the next batch if small:
- `(k ? 0 : p) + 1` loses the row size when the first arm is a null constant.
- A global row pointer initialized with braces (`{a + 1}`), with a cast, or with `&s.m[1]` steps by elements.
- `(*p++)[1].c = 5` with rows of structs is rejected. The parent accepted it and computed the wrong address.
- BUG-278 needs no volatile: an unused inner array that hides a pointer in a doubly nested block is enough (scratch case z2.c).
- Nested blocks that hide arrays, 40 deep, compile in 0.084 s instead of 0.053 s, with the same growth.

## Checks
| Check | Result |
|---|---|
| Proof at c6f3cfce (full gate, raw output twice, fuzz, rows) | PASS 7/7. BLK1 171 ok / 1 INVALID / 28 limit-only, BLK2 183 / 17, FLT 118 ok / 2 INVALID, FRONT 34 ok; local, mint, bee |
| Unit tests at c6f3cfce | 669 passed |
| Performance rows | none changed, 16 appended |
| Raw output against the parent | 440 differences over 5 modes. The release modes are covered by the suite. 145 programs differ with -g; all were built with -g on both trees and run: every program the parent has prints the same, the 14 new ones match clang |
| Sanitizers (mint, bee) at c6f3cfce | PASS, 4300 compiles, no finding |
| Compile scaling at c6f3cfce, same host | Standard probes equal to the parent. One dccpeep reading of 0.184 s against 0.130 s was noise: five repeats give medians of 0.172 s and 0.170 s. Shapes of the changed passes are no slower beyond noise; 400 nested blocks with declarations 2.152 s -> 0.289 s |
| Adversarial review 2 at c6f3cfce | NON-BLOCKING ONLY. The initializer cases and 330 of its 760 random programs ran one commit earlier, before a change to dcc_ast_classify.c only |

Note: with -g only, 10 of the 145 programs got slower: tforhid by 1.5% (214512 -> 217752 cycles), tvarshd2 by 0.8%, the others by 0.6% or less (tshlcnt 20869453 -> 20954653). The kernel views keep the form of the release builds; no row measures -g. Most programs that differ with -g got faster, because a dead load of a constant's empty slot is gone.

Note: dcc_ast_capture.c was edited in the worktree while fuzz round 1 ran. The hosts had already copied the committed file (checked by hash) and the local run used the binary built before the edit, so the round counts.

Note: the first gate, at c4caf4f0, failed in three unit-test modules. One failure was real: names in `sizeof(a[0])` had started to need the M1 rename (fixed in fa8f4d0e). The others pinned the old late binding of row, function-pointer and volatile families, or view and scan counts; they now pin the new behaviour.

Note: narrowing every long pointer offset explicitly was tried and dropped. It cost tvapinit 40072 -> 42857 cycles and tvaiyhom 27 cycles.

## QUESTIONS FOR DAVE
(none yet)
