# AST-builder coverage: late-binding repairs after parsing

Baseline `B0`; compared: `S4e`, `S4f`. 76 counter keys known to the baseline.
Corpus: the 4261 compiles (file x configuration) that every tree produced; excluded because a tree failed to compile them or lacked them: B0 0, S4e 56, S4f 65.

## Headline

* Repair events: **62% fewer** than the baseline (3460453 -> 1329891). Repairs still applied: 38% of the baseline.
* Compiles touched by repairs (apps): 30% fewer (70103 -> 48965).
* Repair-free compiles (fully bound at AST build): 7.0% now, 6.4% at the baseline.

## Trees

| | B0 | S4e | S4f |
|---|---:|---:|---:|
| revision | d233e20f Add DCC_BIND_STATS counters and the bind-stats census (B0) | c059ea8a Save the orchestration state after the S4e batch | 65599fab Read a hiding name by its own declaration |
| repair events | 3460453 | 2418437 | 1329891 |
| change vs baseline | +0% | -30% | -62% |
| apps (compiles touched, summed over keys) | 70103 | 60607 | 48965 |
| repair-free compiles | 273 / 4261 (6.4%) | 273 / 4261 (6.4%) | 297 / 4261 (7.0%) |
| compile failures (whole census) | 87 | 54 | 55 |

## By repair family (events)

| | B0 | S4e | S4f |
|---|---:|---:|---:|
| A | 2137159 (+0%) | 1354730 (-37%) | 279508 (-87%) |
| D | 142015 (+0%) | 59720 (-58%) | 52217 (-63%) |
| M | 779964 (+0%) | 683745 (-12%) | 677924 (-13%) |
| MX | 267 (+0%) | 207 (-22%) | 207 (-22%) |
| P | 401048 (+0%) | 320035 (-20%) | 320035 (-20%) |

## Repair-free compiles by corpus group

| | B0 | S4e | S4f |
|---|---:|---:|---:|
| extended | 201 / 609 (33.0%) | 201 / 609 (33.0%) | 216 / 609 (35.5%) |
| fuzz-BLK1 | 0 / 597 (0.0%) | 0 / 597 (0.0%) | 0 / 597 (0.0%) |
| fuzz-BLK2 | 0 / 600 (0.0%) | 0 / 600 (0.0%) | 0 / 600 (0.0%) |
| tests | 72 / 2455 (2.9%) | 72 / 2455 (2.9%) | 81 / 2455 (3.3%) |

## Movement of the baseline keys (S4f vs B0)

| keys | count |
|---|---:|
| zero events now | 7 |
| down 90% or more | 11 |
| down 50-90% | 13 |
| down 10-50% | 13 |
| within 10% | 23 |
| up more than 10% | 2 |

## Largest repairs still applied (S4f)

| key | events now | baseline | change | compiles touched |
|---|---:|---:|---:|---:|
| `M2.retype_untyped` | 312083 | 395703 | -21% | 3658 |
| `M2.retype_address` | 189438 | 189441 | -0% | 2283 |
| `P2.block_probe` | 150968 | 226452 | -33% | 1960 |
| `A1.ident_hidden` | 90063 | 167496 | -46% | 1291 |
| `A2.base_unresolved` | 86562 | 266760 | -68% | 2016 |
| `M1.alias_noted` | 81158 | 81149 | +0% | 2008 |
| `P2.block_probe_mir` | 75484 | 75484 | +0% | 1960 |
| `P3.decl_preserved` | 63595 | 63595 | +0% | 1876 |
| `D.sizeof` | 44988 | 45018 | -0% | 1627 |
| `A1.mir_ident_symbol_hidden` | 37806 | 59268 | -36% | 1281 |
| `A5.ident_type_int` | 31636 | 1163075 | -97% | 890 |
| `A1.hidden_sym` | 27211 | 40557 | -33% | 1297 |
| `M5.array_subscript` | 21065 | 21080 | -0% | 2569 |
| `M6.binary_types` | 12303 | 13008 | -5% | 1578 |
| `M1.alias_rewrite` | 11234 | 11180 | +0% | 1999 |

## How to read this

* The numbers count late-binding repairs that still fire after parsing (`scripts/bind-stats.py`, DCC_BIND_STATS), not source constructs. The share the AST build now handles is the fall in repair events and in compiles touched.
* Only counter keys the baseline knows are counted, so counters added later for new machinery do not hide progress.
* A* counters count every expression rebuild, so event totals overstate applications; use the apps rows for the steadier view. Repair-free compiles is the strictest measure: one repair anywhere in a compile removes it.
* Deleting a repair is only safe once its counter is zero on the census and on every fuzz window.
