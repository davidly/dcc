# AST-builder coverage: late-binding repairs after parsing

Baseline `B0`; compared: `OLD`, `now`. 74 counter keys known to the baseline.
Corpus: the 4261 compiles (file x configuration) that every tree produced; excluded because a tree failed to compile them or lacked them: B0 0, OLD 356, now 365.

## Headline

* Repair events: **100% fewer** than the baseline (3368124 -> 2040). Repairs still applied: 0% of the baseline.
* Compiles touched by repairs (apps): 100% fewer (66096 -> 272).
* Repair-free compiles (fully bound at AST build): 94.5% now, 6.4% at the baseline.

## Trees

| | B0 | OLD | now |
|---|---:|---:|---:|
| revision | d233e20f Add DCC_BIND_STATS counters and the bind-stats census (B0) | 7bab40fa Test the skipped loop merges and typed inputs without the M2 repairs | 2e58fbb2 Widen the range of one fuzz tally |
| repair events | 3368124 | 8930 | 2040 |
| change vs baseline | +0% | -100% | -100% |
| apps (compiles touched, summed over keys) | 66096 | 1179 | 272 |
| repair-free compiles | 273 / 4261 (6.4%) | 3609 / 4261 (84.7%) | 4025 / 4261 (94.5%) |
| compile failures (whole census) | 87 | 55 | 54 |

## By repair family (events)

| | B0 | OLD | now |
|---|---:|---:|---:|
| A | 2137159 (+0%) | 8714 (-100%) | 1824 (-100%) |
| D | 142015 (+0%) | 0 (-100%) | 0 (-100%) |
| M | 687635 (+0%) | 84 (-100%) | 84 (-100%) |
| MX | 267 (+0%) | 132 (-51%) | 132 (-51%) |
| P | 401048 (+0%) | 0 (-100%) | 0 (-100%) |

## Repair-free compiles by corpus group

| | B0 | OLD | now |
|---|---:|---:|---:|
| extended | 201 / 609 (33.0%) | 582 / 609 (95.6%) | 609 / 609 (100.0%) |
| fuzz-BLK1 | 0 / 597 (0.0%) | 381 / 597 (63.8%) | 516 / 597 (86.4%) |
| fuzz-BLK2 | 0 / 600 (0.0%) | 408 / 600 (68.0%) | 550 / 600 (91.7%) |
| tests | 72 / 2455 (2.9%) | 2238 / 2455 (91.2%) | 2350 / 2455 (95.7%) |

## Movement of the baseline keys (now vs B0)

| keys | count |
|---|---:|
| zero events now | 54 |
| down 90% or more | 8 |
| down 50-90% | 0 |
| down 10-50% | 3 |
| within 10% | 2 |
| up more than 10% | 0 |

## Largest repairs still applied (now)

| key | events now | baseline | change | compiles touched |
|---|---:|---:|---:|---:|
| `A5.ident_type_int` | 1044 | 1163075 | -100% | 25 |
| `A10.block_enum_value` | 310 | 435 | -29% | 18 |
| `A12.call_result_int` | 294 | 474 | -38% | 11 |
| `MX.struct_unary_elide` | 114 | 207 | -45% | 102 |
| `A2.deferred_types_binary` | 63 | 200703 | -100% | 9 |
| `A2.base_unresolved` | 55 | 266760 | -100% | 9 |
| `A10.block_enum_shadowed` | 42 | 45 | -7% | 9 |
| `M4.infer_pointee` | 36 | 10951 | -100% | 30 |
| `M5.index_stride` | 33 | 1677 | -98% | 27 |
| `MX.struct_call_store` | 18 | 18 | +0% | 15 |
| `A4.by_form_hidden` | 16 | 12420 | -100% | 2 |
| `M6.scoped_types` | 12 | 7141 | -100% | 12 |
| `M1.object_rebind` | 3 | 48 | -94% | 3 |

## Bookkeeping (not repairs, in none of the numbers above): events / compiles touched

| | B0 | OLD | now |
|---|---:|---:|---:|
| `M1.alias_noted` | 81149 / 2008 | 81158 / 2008 | 81158 / 2008 |
| `M1.alias_rewrite` | 11180 / 1999 | 11231 / 1999 | 11231 / 1999 |

## How to read this

* The numbers count late-binding repairs that still fire after parsing (`scripts/bind-stats.py`, DCC_BIND_STATS), not source constructs. The share the AST build now handles is the fall in repair events and in compiles touched.
* Only counter keys the baseline knows are counted, so counters added later for new machinery do not hide progress.
* A* counters count every expression rebuild, so event totals overstate applications; use the apps rows for the steadier view. Repair-free compiles is the strictest measure: one repair anywhere in a compile removes it.
* Deleting a repair is only safe once its counter is zero on the census and on every fuzz window.
