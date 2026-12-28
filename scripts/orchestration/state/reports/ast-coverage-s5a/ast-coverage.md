# AST-builder coverage: late-binding repairs after parsing

Baseline `B0`; compared: `S4h`, `now`. 76 counter keys known to the baseline.
Corpus: the 4261 compiles (file x configuration) that every tree produced; excluded because a tree failed to compile them or lacked them: B0 0, S4h 164, now 209.

## Headline

* Repair events: **94% fewer** than the baseline (3460453 -> 217795). Repairs still applied: 6% of the baseline.
* Compiles touched by repairs (apps): 78% fewer (70103 -> 15201).
* Repair-free compiles (fully bound at AST build): 40.1% now, 6.4% at the baseline.

## Trees

| | B0 | S4h | now |
|---|---:|---:|---:|
| revision | d233e20f Add DCC_BIND_STATS counters and the bind-stats census (B0) | c6f3cfce Type a name without a record by its spelling | e5c3f233 Delete two functions that nothing calls |
| repair events | 3460453 | 542280 | 217795 |
| change vs baseline | +0% | -84% | -94% |
| apps (compiles touched, summed over keys) | 70103 | 27219 | 15201 |
| repair-free compiles | 273 / 4261 (6.4%) | 1706 / 4261 (40.0%) | 1709 / 4261 (40.1%) |
| compile failures (whole census) | 87 | 55 | 54 |

## By repair family (events)

| | B0 | S4h | now |
|---|---:|---:|---:|
| A | 2137159 (+0%) | 52950 (-98%) | 51807 (-98%) |
| D | 142015 (+0%) | 47707 (-66%) | 47557 (-67%) |
| M | 779964 (+0%) | 121456 (-84%) | 118299 (-85%) |
| MX | 267 (+0%) | 132 (-51%) | 132 (-51%) |
| P | 401048 (+0%) | 320035 (-20%) | 0 (-100%) |

## Repair-free compiles by corpus group

| | B0 | S4h | now |
|---|---:|---:|---:|
| extended | 201 / 609 (33.0%) | 510 / 609 (83.7%) | 513 / 609 (84.2%) |
| fuzz-BLK1 | 0 / 597 (0.0%) | 0 / 597 (0.0%) | 0 / 597 (0.0%) |
| fuzz-BLK2 | 0 / 600 (0.0%) | 0 / 600 (0.0%) | 0 / 600 (0.0%) |
| tests | 72 / 2455 (2.9%) | 1196 / 2455 (48.7%) | 1196 / 2455 (48.7%) |

## Movement of the baseline keys (now vs B0)

| keys | count |
|---|---:|
| zero events now | 36 |
| down 90% or more | 15 |
| down 50-90% | 2 |
| down 10-50% | 4 |
| within 10% | 10 |
| up more than 10% | 2 |

## Largest repairs still applied (now)

| key | events now | baseline | change | compiles touched |
|---|---:|---:|---:|---:|
| `M1.alias_noted` | 81158 | 81149 | +0% | 2008 |
| `D.sizeof` | 44874 | 45018 | -0% | 1627 |
| `A1.hidden_sym` | 27127 | 40557 | -33% | 1297 |
| `A1.mir_ident_symbol_hidden` | 17217 | 59268 | -71% | 1281 |
| `M6.binary_types` | 11787 | 13008 | -9% | 1581 |
| `M1.alias_rewrite` | 11234 | 11180 | +0% | 1999 |
| `M3.deferred_sizeof` | 11027 | 11033 | -0% | 1627 |
| `A5.ident_type_int` | 3039 | 1163075 | -100% | 177 |
| `A1.ident_hidden` | 2954 | 167496 | -98% | 316 |
| `D.incdec_type` | 2428 | 17175 | -86% | 1051 |
| `M2.retype_load` | 1056 | 1086 | -3% | 495 |
| `M2.retype_store` | 864 | 864 | +0% | 333 |
| `M2.merge_to_load` | 513 | 513 | +0% | 414 |
| `M2.declared_constant` | 366 | 372 | -2% | 288 |
| `A1.mir_ident_name_hidden` | 357 | 321 | +11% | 36 |

## How to read this

* The numbers count late-binding repairs that still fire after parsing (`scripts/bind-stats.py`, DCC_BIND_STATS), not source constructs. The share the AST build now handles is the fall in repair events and in compiles touched.
* Only counter keys the baseline knows are counted, so counters added later for new machinery do not hide progress.
* A* counters count every expression rebuild, so event totals overstate applications; use the apps rows for the steadier view. Repair-free compiles is the strictest measure: one repair anywhere in a compile removes it.
* Deleting a repair is only safe once its counter is zero on the census and on every fuzz window.
