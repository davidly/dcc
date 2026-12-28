VERDICT: BLOCKING

Branch bind/s4e at 499d8f6f (src identical to dacb7fcb), parent bc76fba3.
Probes: `~/dcc-plan/probe/s4e/cr/` (`gen1.py`..`gen3.py`, `perf.py`; shortest reproducers in `r/`).

## BLOCKING

**B1. A for-init integer that hides another object is still read as the hidden object inside a body block that
declares only a tag, an enum, a tagless struct object or a `_Static_assert`.** Wrong with and without dccpeep.

| Reproducer | Hidden object, body | clang | parent | branch |
|---|---|---|---|---|
| `r/b1ptr.c` | `int32_t *z`; `{ struct { int16_t q; } y; y.q = 3; s += z + y.q; }` | 12 | **12** | **39** |
| `r/b1struct.c` | `struct A z`; `{ struct Z { int16_t q; }; s += z; }` | 3 | rejected | 195780 |
| `r/b1enum.c` | `struct A z`; `{ enum { E1 = 2 }; s += z + E1; }` | 9 | rejected | 195810 |
| `r/b1sassert.c` | `struct A z`; `{ _Static_assert(1, "x"); s += z; }` | 3 | rejected | 195780 |
| `r/b1local.c` | local `struct A z`; `{ struct Q { int q; } y = {4}; s += z + y.q; }` | 20 | rejected | 195830 |

`b1ptr.c` is a regression (the parent is right). The struct cases were rejected and now compile to wrong code. Hidden
arrays and floats are wrong on both trees, with different output.
Cause: `ast_outer_misstates` is only consulted when `decl_id != 0` (`dcc_ast_build.c`, `p_primary`). The binder gives
up on such a span (counters `S2c1.bind_gave_up`, `S2e8.span_fallback.tag_only`) and leaves a barrier record, for which
`ast_bind_lookup_ident` returns 0. Uses of `z` in that block therefore keep the outer symbol, while the loop header uses
the variable. The counters show this; I did not test a fix. Relaxing `barrier_holds` for for-init symbols does not help.

**B2. `ast_bound_pointer_type` makes subtraction chains cubic and nested differences exponential.**
Seconds on the loaded local host, one run each, parent then branch:

| Shape (in `if (k) { }`) | parent | branch |
|---|---|---|
| `b-b-...`, 200 / 400 / 800 terms (plain `int32_t`) | 0.04 / 0.11 / 0.36 | 0.07 / 0.36 / 2.51 |
| `0-(q-p)-(q-p)...`, 200 / 400 / 800 | 0.28 / 0.11 / 0.45 | 0.42 / 1.23 / 8.85 |
| `p-(p-(...q))`, depth 28 / 40 / 48 / 56 | 0.016 / 0.023 / 0.024 / 0.031 | 0.021 / 0.30 / 4.11 / over 20 (killed) |

Calls to the function for the first shape: 42.9M at 400 terms, 342.6M at 800 (8x per doubling). With it stubbed to
return 0 the 400 and 800 cases take 0.12 s and 0.45 s. `ast_expr_type_for_sizeof` calls it at each `-` level, and it
walks the left chain again and calls `ast_expr_type_for_sizeof(n->b)` itself. The shapes are contrived (100 terms cost
nothing noticeable), but they pass the 3x limit and the AGENTS.md rule. The bound type should be computed once per node.

## tviewfb and the added commits: OK

The overlap explanation holds. In the parent `f2` reserves 14 bytes, `w11` is the byte at ix-9, and a word spill is
stored at ix-10/ix-9. dccpeep then drops `ld (ix-9),l`, the store to w11. The branch reserves 18 bytes, the spill moves
to ix-14/ix-13 and the store stays: one `ld (ix+d),r`, 19 T-states = 12887 - 12868. The final assembly differs in
nothing else but the frame size and spill offsets. `tscanfrm`, `ttagmem`, `tblkpar` and `tforhid` all fail on the parent
and match clang on the branch, with and without dccpeep. I did not re-measure the perf rows.

## NON-BLOCKING

1. The comment on `ast_outer_misstates` is wrong: "The replay corrects an integer that is no wider". `int16_t` over
   `uint16_t`, `uint16_t` over `int16_t`, and `int32_t` over `uint8_t` with negative values are wrong on both trees
   (`gaps/s4ex01`, `s4ex02`, `s4ex15`).
2. `const` and `volatile` for-init integers over an array, float or struct are still wrong or rejected (`s4ex03`, `s4ex04`),
   so the CHANGELOG line is too broad.
3. The member-name fix misses members after a nested struct, union or enum body: the inner `{` sets `in_members` to 0
   because its depth is not 0 (`dcc_ast_build.c`, `ast_build_decl_span`). `enum { c = 3 }; struct { struct { int y; }
   in; int c; } q;` still ends in "MIR emission is required" (`s4ex10`). This cause is from reading, not a tested fix.
4. A member named like a local of the same or outer block is still fatal on both trees (`s4ex09`).
5. Diagnostics: 40 invalid or odd statements compared; three changed text, all still rejected. Two are better.
   `(q - la) = 3` went from DCC-E0920 to the generic DCC-E1002.

Other parent bugs saved in `~/dcc-plan/gaps/`: `s4ex05`-`s4ex08` (float, struct, pointer, array for-init hiding an integer),
`s4ex11` (`(k ? pb->v : la)[1]`), `s4ex12` (for-init hiding a typedef name), `s4ex13` (volatile array difference),
`s4ex14` (`(k + 1)[ar[1]]`).

## Compared

| What | Size | Result |
|---|---|---|
| clang oracle g1 (default, nonarrow, nopeep) | 300 | 146 fixed, 88 OK, 60 same-wrong, 4 diff-wrong, 2 no oracle. Of the 4: 1 is B1, 2 are host `sizeof` differences, 1 is my unsequenced probe |
| clang oracle g2 (default, nopeep) | 134 | 62 fixed, 34 OK, 21 same-wrong, 12 diff-wrong (all B1), 5 no oracle |
| clang oracle g3 (default, nopeep) | 95 | 46 fixed, 34 OK, 13 diff-wrong and 1 regression (all B1), 1 no oracle |
| ASan/UBSan of the compiler (sansplit) | 529 x 4 modes | PASS |
| audit, S3P1, S3P4 and MIR-cache verify, each plain, `-g`, `-fno-narrow` | 529 | same accept/reject counts as plain; no `#d` leak. S3P1 verify aborts on 8 files, the same 8 with the same message on the parent |

Frames: 42 g3 programs built around a statement the scan rejects, plus the g1 set (compound literals, struct returns,
VLA, volatile, switch, nested scopes, static and inline functions). No wrong output and no false `check_frame_size` fatal;
one of the 42 had no oracle. I could not reach any of the four deleted repairs with a valid program that worked on the parent.
130 nested compound literals are fatal on both trees; only the message differs.

## Not covered

- Parent-versus-branch output comparison (rgsplit) over tests/ and the gen4..g7 corpora, `-gline`, and generated programs
  built with the stack check on: left to the proof run.
- `check-compile-scaling.py`, remote timing, and the dead-code count.
- `_Bool` for-init beyond two programs; `long long` is not supported by dcc.

# Second pass

VERDICT: NON-BLOCKING ONLY (head c1817f230de198015c5aab9938c96a6d53bdfb4c, delta from 499d8f6f)

**B1 is fixed.** The first-pass shapes are in `tforhid`, which matches clang. New probes (`gen4.py`, `gen5.py`) put 27
declarations of `z` below a for-init `z` whose span the bind may give up on, for two outer types: nested parentheses, function
pointers, 14 declarators, enumerators, typedefs, tagless structs. No name was bound outward wrongly. From reading, the scan
does miss `((z))`, `(*(z))`, `z(` and an enumerator before `}`. dcc's parser rejects the extra parentheses, and the enumerator
forms gave the right value. Long names (over 31 characters) and block function declarations were checked by reading only.
`barrier_decl` points into the AST arena; the build releases the overlay on success and on failure, so I see no stale use.

**B2 is fixed.** Every chain and nesting probe takes the parent's time (800-term `b-b-...` 0.40 / 0.39 s, 800 differences
0.43 / 0.41 s, nesting depth 64 0.04 / 0.04 s). 800 static assertions: 0.045 / 0.054 s. `decl_id` on an `AST_BINARY` is read
only by `ast_bound_pointer_type`; every `mir_copy_ident_name` caller passes an identifier. No other code reads the field.

`tforhid` and `ttagmem` fail on the parent and match clang on the branch, with and without dccpeep. Perf rows not re-measured.

## NON-BLOCKING (wrong on both trees)

1. The new CHANGELOG and compiler-bugs text ("an integer of another width or sign is read as itself") is still too broad.
   - `int32_t` over `int8_t`: `/`, `%`, `*` and `>>` are wrong, e.g. `-70000 / 3` gives -1488 (`gaps/s4ex17`). In
     `ast_outer_misstates` this pair is wider and signed, so it returns 0. The function comment implies it needs no correction.
   - `sizeof z` gives the hidden object's size for the pairs it leaves alone, e.g. `int32_t` over `int16_t` (`gaps/s4ex18`).
2. `(*z)(3)` through a block function pointer that hides a global struct or array gives a wrong value, with no for-init needed
   (`gaps/s4ex16`). Inside a for-init loop hiding a struct the parent rejected it and the branch now compiles it wrong
   (`g5/f033.c`). I count it as the existing bug becoming reachable, not a new one.

## Compared

| What | Size | Result |
|---|---|---|
| clang oracle g4 (default, nopeep) | 176 | 37 fixed, 68 OK, 47 same-wrong, 12 diff-wrong, 12 no oracle (my probes ran past an array). Diff-wrong: 6 rejected with another message position or text, 1 is item 2, 5 are 16-bit `int` differences |
| chk.sh g5 (nopeep only) | 74 | no program right on the parent and wrong on the branch |
| compile times | 20 | no slowdown |

The g5 splitter run was stopped in the queue behind the proof, so g5 ran locally without dccpeep. Total 256 programs, above the
requested 200. Not covered: sanitizers on the delta, rgsplit, `-g`/`-gline`, stack check, and the g1-g3 rerun (yours).

# Third pass

VERDICT: NON-BLOCKING ONLY (head e801a21d4adb21a31ecb96cbc293ce1d04c05341, delta from 68a385dc)

HEAD was 7dcd8535 when I started; e801a21d differs from it only in `scripts/tests/test_debug_param_locations.py`.

- **Every path sets the field first.** Only `mir_emit_debug_locations` reads `debug_param_shift`. It is reached with registers
  allowed only from `mir_emit_debug_events`, whose callers are all in the homed and spilled emitters. Each emitter assigns the
  field unconditionally on each attempt before its first event, so nothing stale can remain from another function or a rejected
  candidate. The third caller, `mir_emit_first_debug_location`, passes `allow_registers` = 0 and never reaches the read.
- **The spilled emitter does not move parameters relative to IX.** From reading, its main path has no IY push ahead of the
  frame, and its semantic kernels do not run when debug output is on. The probe below agrees.
- **Output without `-gline` is unchanged.** The only read is behind `opt_debug_lines`.

Probe (`gline.py`, 50 programs from tests/, base built in `~/dcc-wt/cr-s4e`):

| Check | Result |
|---|---|
| plain, `-g`, `-fno-stk`, `-fno-narrow` | 200 of 200 outputs identical |
| `-gline` with default, `-fno-stk`, `-fno-narrow`: lines other than `;@dcc-loc` | identical |
| parameter offset against the pushes before `push ix`, base | 35418 wrong, 8220 right |
| same, head | 0 wrong, 43638 right (1332 of them with IY pushed) |

The new unit test passes on the head and fails on 68a385dc.

NON-BLOCKING, on both trees: a function emitted without a frame never sets up IX, but its parameters are still reported as
`frame 4` and so on (`int id(int a, int b) { return a + b; }`; 7449 records in the probe). A debugger that reads them relative
to IX uses the caller's IX. I did not test the debugger itself.
