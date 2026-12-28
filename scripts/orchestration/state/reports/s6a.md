# S6, first part: gate tooling and BUG-296 landed, deferred sizeof parked

Parent: 3064c1e2. Final code commit: d60dccc3 (branch `s6-narrow`).

## Landed
- The full gate also runs the MIR host tests (plain build; the ASan/UBSan build stays in prepush).
- The census lists `M1.alias_noted` and `M1.alias_rewrite` as bookkeeping, in none of the repair totals (approved by Dave).
- BUG-296: an int array or register scalar kept in bytes showed the narrowed size to a `sizeof` in a declaration, a type
  name or a constant expression (`int16_t a[3], b[sizeof a];`). The test read the speculative tree, which has none of
  these; it now reads the tokens of the range just parsed, once per proof. Test `tnarsz`.
- Recorded with reproducers: BUG-295, 297 to 302.

## Parked: local branch `s6-sizeof-parked` (01ab4709)
Settling `sizeof` at lowering deletes `D.sizeof` and `M3.deferred_sizeof` (about 290 lines). The review found no operand whose
size at lowering differs from the final one, and the output was the same in the eight option sets without `-g`. It needs the
length of a `static` array when it is declared (BUG-295), and that fix was BLOCKING twice:
1. A string counted as one scalar in structs without inner braces. Fixed on the branch.
2. Diagnostics suppressed in `initializer_array_extent()` are lost for a compound literal under `sizeof`, which is never
   emitted: suppress in `decl_omitted_extent()` only. And `static struct T x[][2] = {{1,2},{3,4}}` is rejected: the count
   reads a brace group as one struct, the static emitter reads it as a row (BUG-301).
Also wrong there: a string in a `char` array of three or more dimensions counts one stride instead of one innermost row.

## Census (`reports/ast-coverage-s6a/`, 4261 compiles)
| | Start (B0) | S5c (before) | now |
|---|---:|---:|---:|
| repair events, without the M1 pair | 3368124 | 82224 | 82224 |
| repair-free compiles, without the M1 pair | 273 (6.4%) | 2112 (49.6%) | 2112 (49.6%) |
| D.sizeof | 45018 | 44874 | 44874 |
| M3.deferred_sizeof | 11033 | 11027 | 11027 |

No repair was deleted in this landing, so no number moves.

## Checks on d60dccc3
| Check | Result |
|---|---|
| Proof (`s6nar-proof.md`) | PASS 9/9; the output differs only for `tnarsz.c` and a scratch probe of BUG-296, both now as clang |
| Fuzz | BLK1 181 ok, 19 limit-only; BLK2 188 ok, 12 limit-only; FLT 118 ok, 2 invalid; FRONT 34 ok |
| Performance rows | 0 changed, 1 appended |
| Dead code | 102 (limit 103) |
| Sanitizers | PASS, 4416 compiles, no finding |
| Compile scaling | same as the parent, two runs each |
| Review | CLEAN; 300 fuzz programs, 35 fixed, 0 regressions |

No kernel or kernel view changed: the compiler change only keeps some objects wide.

## Older bugs still to record (the parent has them; reproducers in `~/dcc-plan/repro-s6/`)
- `sza.c`: a constant `sizeof` in a statement or typedef of a nested block measures the outer object of the same name.
- `szb.c`: a struct member whose bound measures a local has size 1 in a nested block.
