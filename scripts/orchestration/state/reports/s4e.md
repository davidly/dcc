# S4e: first deletion batch after the Phase 0 census (2026-12-28)

Landed on main as f94166e9, 5c32de9e, 1bf0f825, 68a385dc and e801a21d (parent bc76fba3). Proof: `s4e-proof.md`; review: `s4e-cr.md`.

| Part | Result |
|---|---|
| Counters | More binding guesses counted; FLT and FRONT windows added to the census |
| Deleted repairs | M10/D.compound_address, M5.index_indirect_stride, M6.conditional_phi, A4.lvalue_reversible_pending |
| Binding | Nested-block pointers, member arrays, row steps and plain for-init integers take their declared type |
| Barriers | A span the bind gives up on hides only the names it may declare (`barrier_decl`) |
| Frame | The scan keeps the storage of a statement it rejects; `check_frame_size` is fatal if GEN places more |
| Tests | ttagmem, tblkpar, tforhid, tscanfrm |
| Perf | One existing cell re-recorded with Dave's approval: tviewfb peep 12868 -> 12887. The old count relied on a spill overlapping `w11` |

## Census corrections: zero in the census, but reachable
Do not delete these without a new argument: `M6.widening`, `P5.rewound`, `A9.names_overflow_may_declare`,
`OM.long_name_skipped`, `OM.hider_ineligible`, `M5.index_load_type`, `M4.member_opaque`, `M2.retype_unary`,
`M4.infer_pointee` second run, `M6.refresh_args` third run, `M5.pointer_offset_scaling` second run.

## Checks
- Full gate PASS at 68a385dc. The src tree equals c1817f23, where the other proofs ran.
- ASan/UBSan: 4938 compiles, no finding. Dead code: 102 (limit 103). Compile scaling: no meaningful change from the parent.
- Fuzz: no WRONG. The recorded proof shows its fuzz step as FAIL because the parser added the
  frontend programs to each window; that is fixed, and BLK1 now allows 162 ok (one more than before).
- Loop variable hiding an integer or `_Bool`: 78 combinations, compared with the same program renamed. Parent 35 wrong, branch 0.

## Gaps
Fixed: KV2crx03, KV2crx04, S3p7icrx01, S3p4x266, s4e01, s4e02, s4ex01, s4ex02, s4ex10, s4ex15.
Open: s4ex03-09, s4ex11-14, s4ex16 (block function pointer hiding a global struct or array), s4ex17 (int32_t over int8_t),
s4ex18 (sizeof of a for-init variable). s4ex16 inside a for-init loop that hides a struct went from rejected to wrong code.
