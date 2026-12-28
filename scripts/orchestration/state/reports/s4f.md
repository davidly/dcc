# S4f: declared types at AST build (2026-12-28)

Landed on main as 925ee0ef, b2553b72, d9f64ca5, 76d24b10 and 4aed77d6 (parent ca638310). Proof: `s4f-proof.md`; review: `S4f-cr.md`.
The full census ran at 65599fab, before the review fixes.

| Part | Result |
|---|---|
| Typing | Nested-block and for-init names take their declared type in every build: from the declaration span in the scan, look-ahead and inline builds, from the bound view in the generation build. Enumerators are int |
| Hiding | Every bound declaration drops the hidden outer symbol; objects can hide typedef names |
| Deleted | `peek_simple_unary_type` and `peek_type` (A7: written, never read), `ast_outer_misstates`, the visible-symbol guard, the simple-declaration recogniser (A5.sz_*, A8.simple_type), the unresolved case of `ast_integer_by_form` (A4.by_form_unresolved) |
| Backend | 32-bit signed constant compares branch on flags; byte loop counters stepped and compared in place; inc/dec for small constants |
| dccpeep | `pass_fold_const_sign_extend` dropped A while it was live (S4fx01, wrong code on the parent) |
| Known bugs | BUG-196, 205, 209 fixed; with 210 and 213 (already passing) promoted to tests/tbug*.c |
| Tests | tfortyp, ttdhide, tpeepsxt (fail on the parent); tcmp32k, tbytestp (guard the new fast paths) |
| Perf | No existing row changed |

## Census (4261 compiles, S4e -> S4f)

| | S4e | S4f |
|---|---:|---:|
| all repair events | 2418437 | 1329891 (-45%) |
| A5.ident_type_int | 711094 | 31636 (-96%) |
| A2.base_unresolved | 197328 | 86562 (-56%) |
| A2.deferred_types_binary | 117636 | about 1200 (-99%) |
| M2.retype_untyped | 316607 | 312083 (-1%) |
| M2.retype_address | 189438 | 189438 |
| repair-free compiles | 273 | 297 (7.0%) |

## What still fires
- A5: arrays (about 45%) and struct objects (13%) in the generation build, spans with no recorded type (tag-defining spans, several
  dimensions, array typedefs, function pointers), names bound to nothing.
- M2.retype_untyped / M2.retype_address: MIR stores and addresses are lowered without a type. Typing them at lowering removes about 25k of
  27k events of the quick census, but the hand-tuned matchers in `dcc_mir_machine_*.c` and `dcc_mir_spilled_cfg.c` are keyed on the exact
  `mir.count`/`next_value`; the NOPs the repair leaves are part of the count. fint went from 322.9M to 381.8M cycles; the address half gave
  67 perf regressions. Same cause for arrays (tbytafx tfopenw tforsco tfuzzcl4 tnarwin3 tprintf tregdecl) and structs (bint
  tgnarly torascop tstchain; tppasg2 tvarshd tvarshd2 break) in the generation build.
- NEXT: make those matchers independent of dead instructions (count live instructions, or compact NOPs before matching), then type stores,
  addresses, arrays and structs.

## Other findings
- `narrow_for_counter` never matched a renamed (nested-block) counter; enabling it slowed fint by 35%, so it stays off, now explicitly.
- `A6.unresolved_arith` is zero but reachable while arrays and structs stay untyped in the generation build. Do not delete.
- `*b[1]` and `(*b)[1]` on a two-dimensional array are still rejected (already NEXT (a)).

## Checks
- Full gate PASS, ASan/UBSan 4192 compiles clean, dead code 102 (limit 103), compile scaling as the parent.
- Fuzz: no WRONG. Six more programs fit the compiler's limits, so the recorded tallies moved (BLK1 ok 164, BLK2 ok 174).
- 60 programs of byte counters whose old value is read after the step: no mismatch.
- Review (`S4f-cr.md`): first pass BLOCKING, two regressions in typedef hiding (an object named like its own typedef; a prototype parameter
  named like a typedef hiding it for the next declaration). Both fixed, then NON-BLOCKING ONLY.

## Gaps
Fixed: s4ex03-08, s4ex12, s4ex17, s4ex18, S4fx01. Open: s4ex09, s4ex11, s4ex13, s4ex14, s4ex16 (unchanged); new from the review, all on the parent too:
S4fx02 and S4fx06 (MIR emission required), S4fx03 (struct member named like a typedef), S4fx04 (function pointer parameter named like its
typedef), S4fx05 (nested block: `a[2] = {1, w}, w = 5` reads the later `w`, wrong code).
