# AST-builder coverage: late-binding repairs after parsing

Baseline `B0`; compared: `S4f`, `now`. 76 counter keys known to the baseline.
Corpus: the 4261 compiles (file x configuration) that every tree produced; excluded because a tree failed to compile them or lacked them: B0 0, S4f 65, now 116.

## Headline

* Repair events: **77% fewer** than the baseline (3460453 -> 801911). Repairs still applied: 23% of the baseline.
* Compiles touched by repairs (apps): 42% fewer (70103 -> 40998).
* Repair-free compiles (fully bound at AST build): 23.7% now, 6.4% at the baseline.

## Trees

| | B0 | S4f | now |
|---|---:|---:|---:|
| revision | d233e20f Add DCC_BIND_STATS counters and the bind-stats census (B0) | 65599fab Read a hiding name by its own declaration | 2e2bc463 Record the bugs fixed while typing stores |
| repair events | 3460453 | 1329891 | 801911 |
| change vs baseline | +0% | -62% | -77% |
| apps (compiles touched, summed over keys) | 70103 | 48965 | 40998 |
| repair-free compiles | 273 / 4261 (6.4%) | 297 / 4261 (7.0%) | 1011 / 4261 (23.7%) |
| compile failures (whole census) | 87 | 55 | 55 |

## By repair family (events)

| | B0 | S4f | now |
|---|---:|---:|---:|
| A | 2137159 (+0%) | 279508 (-87%) | 257178 (-88%) |
| D | 142015 (+0%) | 52217 (-63%) | 48882 (-66%) |
| M | 779964 (+0%) | 677924 (-13%) | 175666 (-77%) |
| MX | 267 (+0%) | 207 (-22%) | 150 (-44%) |
| P | 401048 (+0%) | 320035 (-20%) | 320035 (-20%) |

## Repair-free compiles by corpus group

| | B0 | S4f | now |
|---|---:|---:|---:|
| extended | 201 / 609 (33.0%) | 216 / 609 (35.5%) | 420 / 609 (69.0%) |
| fuzz-BLK1 | 0 / 597 (0.0%) | 0 / 597 (0.0%) | 0 / 597 (0.0%) |
| fuzz-BLK2 | 0 / 600 (0.0%) | 0 / 600 (0.0%) | 0 / 600 (0.0%) |
| tests | 72 / 2455 (2.9%) | 81 / 2455 (3.3%) | 591 / 2455 (24.1%) |

## Movement of the baseline keys (now vs B0)

| keys | count |
|---|---:|
| zero events now | 11 |
| down 90% or more | 18 |
| down 50-90% | 8 |
| down 10-50% | 10 |
| within 10% | 20 |
| up more than 10% | 2 |

## Largest repairs still applied (now)

| key | events now | baseline | change | compiles touched |
|---|---:|---:|---:|---:|
| `P2.block_probe` | 150968 | 226452 | -33% | 1960 |
| `A1.ident_hidden` | 90102 | 167496 | -46% | 1291 |
| `A2.base_unresolved` | 83653 | 266760 | -69% | 1974 |
| `M1.alias_noted` | 81158 | 81149 | +0% | 2008 |
| `P2.block_probe_mir` | 75484 | 75484 | +0% | 1960 |
| `P3.decl_preserved` | 63595 | 63595 | +0% | 1876 |
| `D.sizeof` | 44988 | 45018 | -0% | 1627 |
| `A1.mir_ident_symbol_hidden` | 37578 | 59268 | -37% | 1281 |
| `A1.hidden_sym` | 27211 | 40557 | -33% | 1297 |
| `M5.array_subscript` | 21065 | 21080 | -0% | 2569 |
| `A5.ident_type_int` | 15192 | 1163075 | -99% | 503 |
| `M6.binary_types` | 12300 | 13008 | -5% | 1578 |
| `M1.alias_rewrite` | 11234 | 11180 | +0% | 1999 |
| `P1.for_probe` | 11058 | 16587 | -33% | 1311 |
| `M3.deferred_sizeof` | 11033 | 11033 | +0% | 1627 |

## How to read this

* The numbers count late-binding repairs that still fire after parsing (`scripts/bind-stats.py`, DCC_BIND_STATS), not source constructs. The share the AST build now handles is the fall in repair events and in compiles touched.
* Only counter keys the baseline knows are counted, so counters added later for new machinery do not hide progress.
* A* counters count every expression rebuild, so event totals overstate applications; use the apps rows for the steadier view. Repair-free compiles is the strictest measure: one repair anywhere in a compile removes it.
* Deleting a repair is only safe once its counter is zero on the census and on every fuzz window.
