# AST-builder coverage: late-binding repairs after parsing

Baseline `B0`; compared: `S4g`, `now`. 76 counter keys known to the baseline.
Corpus: the 4261 compiles (file x configuration) that every tree produced; excluded because a tree failed to compile them or lacked them: B0 0, S4g 116, now 164.

## Headline

* Repair events: **84% fewer** than the baseline (3460453 -> 542280). Repairs still applied: 16% of the baseline.
* Compiles touched by repairs (apps): 61% fewer (70103 -> 27219).
* Repair-free compiles (fully bound at AST build): 40.0% now, 6.4% at the baseline.

## Trees

| | B0 | S4g | now |
|---|---:|---:|---:|
| revision | d233e20f Add DCC_BIND_STATS counters and the bind-stats census (B0) | 2e2bc463 Record the bugs fixed while typing stores | c6f3cfce Type a name without a record by its spelling |
| repair events | 3460453 | 801911 | 542280 |
| change vs baseline | +0% | -77% | -84% |
| apps (compiles touched, summed over keys) | 70103 | 40998 | 27219 |
| repair-free compiles | 273 / 4261 (6.4%) | 1011 / 4261 (23.7%) | 1706 / 4261 (40.0%) |
| compile failures (whole census) | 87 | 55 | 55 |

## By repair family (events)

| | B0 | S4g | now |
|---|---:|---:|---:|
| A | 2137159 (+0%) | 257178 (-88%) | 52950 (-98%) |
| D | 142015 (+0%) | 48882 (-66%) | 47707 (-66%) |
| M | 779964 (+0%) | 175666 (-77%) | 121456 (-84%) |
| MX | 267 (+0%) | 150 (-44%) | 132 (-51%) |
| P | 401048 (+0%) | 320035 (-20%) | 320035 (-20%) |

## Repair-free compiles by corpus group

| | B0 | S4g | now |
|---|---:|---:|---:|
| extended | 201 / 609 (33.0%) | 420 / 609 (69.0%) | 510 / 609 (83.7%) |
| fuzz-BLK1 | 0 / 597 (0.0%) | 0 / 597 (0.0%) | 0 / 597 (0.0%) |
| fuzz-BLK2 | 0 / 600 (0.0%) | 0 / 600 (0.0%) | 0 / 600 (0.0%) |
| tests | 72 / 2455 (2.9%) | 591 / 2455 (24.1%) | 1196 / 2455 (48.7%) |

## Movement of the baseline keys (now vs B0)

| keys | count |
|---|---:|
| zero events now | 19 |
| down 90% or more | 24 |
| down 50-90% | 2 |
| down 10-50% | 6 |
| within 10% | 16 |
| up more than 10% | 2 |

## Largest repairs still applied (now)

| key | events now | baseline | change | compiles touched |
|---|---:|---:|---:|---:|
| `P2.block_probe` | 150968 | 226452 | -33% | 1960 |
| `M1.alias_noted` | 81158 | 81149 | +0% | 2008 |
| `P2.block_probe_mir` | 75484 | 75484 | +0% | 1960 |
| `P3.decl_preserved` | 63595 | 63595 | +0% | 1876 |
| `D.sizeof` | 44979 | 45018 | -0% | 1627 |
| `A1.hidden_sym` | 27295 | 40557 | -33% | 1297 |
| `A1.mir_ident_symbol_hidden` | 17217 | 59268 | -71% | 1281 |
| `M6.binary_types` | 11787 | 13008 | -9% | 1581 |
| `M1.alias_rewrite` | 11234 | 11180 | +0% | 1999 |
| `P1.for_probe` | 11058 | 16587 | -33% | 1311 |
| `M3.deferred_sizeof` | 11033 | 11033 | +0% | 1627 |
| `P3.neutralize_since` | 6717 | 6717 | +0% | 1278 |
| `P3.decl_neutralized` | 6684 | 6684 | +0% | 1272 |
| `P1.for_probe_mir` | 5529 | 5529 | +0% | 1311 |
| `A5.ident_type_int` | 3636 | 1163075 | -100% | 184 |

## How to read this

* The numbers count late-binding repairs that still fire after parsing (`scripts/bind-stats.py`, DCC_BIND_STATS), not source constructs. The share the AST build now handles is the fall in repair events and in compiles touched.
* Only counter keys the baseline knows are counted, so counters added later for new machinery do not hide progress.
* A* counters count every expression rebuild, so event totals overstate applications; use the apps rows for the steadier view. Repair-free compiles is the strictest measure: one repair anywhere in a compile removes it.
* Deleting a repair is only safe once its counter is zero on the census and on every fuzz window.
