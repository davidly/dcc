# AST-builder coverage: late-binding repairs after parsing

Baseline `B0`; compared: `OLD`, `now`. 74 counter keys known to the baseline.
Corpus: the 4261 compiles (file x configuration) that every tree produced; excluded because a tree failed to compile them or lacked them: B0 0, OLD 548, now 560.

## Headline

* Repair events: **100% fewer** than the baseline (3368124 -> 511). Repairs still applied: 0% of the baseline.
* Compiles touched by repairs (apps): 100% fewer (66096 -> 114).
* Repair-free compiles (fully bound at AST build): 97.7% now, 6.4% at the baseline.

## Trees

| | B0 | OLD | now |
|---|---:|---:|---:|
| revision | d233e20f Add DCC_BIND_STATS counters and the bind-stats census (B0) | 7c880a43 Keep a Boolean that only the jump target of its test reads in dccpeep (BUG-426) | 8a6e6657 Keep typedefs over array bounds, and more rows of typedef'd pointers (BUG-442, BUG-443) |
| repair events | 3368124 | 511 | 511 |
| change vs baseline | +0% | -100% | -100% |
| apps (compiles touched, summed over keys) | 66096 | 114 | 114 |
| repair-free compiles | 273 / 4261 (6.4%) | 4162 / 4261 (97.7%) | 4162 / 4261 (97.7%) |
| compile failures (whole census) | 87 | 54 | 54 |

## By repair family (events)

| | B0 | OLD | now |
|---|---:|---:|---:|
| A | 2137159 (+0%) | 418 (-100%) | 418 (-100%) |
| D | 142015 (+0%) | 0 (-100%) | 0 (-100%) |
| M | 687635 (+0%) | 75 (-100%) | 75 (-100%) |
| MX | 267 (+0%) | 18 (-93%) | 18 (-93%) |
| P | 401048 (+0%) | 0 (-100%) | 0 (-100%) |

## Repair-free compiles by corpus group

| | B0 | OLD | now |
|---|---:|---:|---:|
| extended | 201 / 609 (33.0%) | 609 / 609 (100.0%) | 609 / 609 (100.0%) |
| fuzz-BLK1 | 0 / 597 (0.0%) | 576 / 597 (96.5%) | 576 / 597 (96.5%) |
| fuzz-BLK2 | 0 / 600 (0.0%) | 591 / 600 (98.5%) | 591 / 600 (98.5%) |
| tests | 72 / 2455 (2.9%) | 2386 / 2455 (97.2%) | 2386 / 2455 (97.2%) |

## Movement of the baseline keys (now vs B0)

| keys | count |
|---|---:|
| zero events now | 57 |
| down 90% or more | 7 |
| down 50-90% | 0 |
| down 10-50% | 1 |
| within 10% | 2 |
| up more than 10% | 0 |

## Largest repairs still applied (now)

| key | events now | baseline | change | compiles touched |
|---|---:|---:|---:|---:|
| `A10.block_enum_value` | 310 | 435 | -29% | 18 |
| `A5.ident_type_int` | 60 | 1163075 | -100% | 3 |
| `A10.block_enum_shadowed` | 42 | 45 | -7% | 9 |
| `M4.infer_pointee` | 36 | 10951 | -100% | 30 |
| `M5.index_stride` | 33 | 1677 | -98% | 27 |
| `MX.struct_call_store` | 18 | 18 | +0% | 15 |
| `M1.object_rebind` | 3 | 48 | -94% | 3 |
| `M6.scoped_types` | 3 | 7141 | -100% | 3 |
| `A2.base_unresolved` | 3 | 266760 | -100% | 3 |
| `A2.deferred_types_binary` | 3 | 200703 | -100% | 3 |

## Bookkeeping (not repairs, in none of the numbers above): events / compiles touched

| | B0 | OLD | now |
|---|---:|---:|---:|
| `M1.alias_noted` | 81149 / 2008 | 81155 / 2008 | 81155 / 2008 |
| `M1.alias_rewrite` | 11180 / 1999 | 11231 / 1999 | 11231 / 1999 |

## How to read this

* The numbers count late-binding repairs that still fire after parsing (`scripts/bind-stats.py`, DCC_BIND_STATS), not source constructs. The share the AST build now handles is the fall in repair events and in compiles touched.
* Only counter keys the baseline knows are counted, so counters added later for new machinery do not hide progress.
* A* counters count every expression rebuild, so event totals overstate applications; use the apps rows for the steadier view. Repair-free compiles is the strictest measure: one repair anywhere in a compile removes it.
* Deleting a repair is only safe once its counter is zero on the census and on every fuzz window.
