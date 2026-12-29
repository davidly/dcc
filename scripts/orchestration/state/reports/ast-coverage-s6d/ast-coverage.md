# AST-builder coverage: late-binding repairs after parsing

Baseline `B0`; compared: `OLD`, `now`. 74 counter keys known to the baseline.
Corpus: the 4261 compiles (file x configuration) that every tree produced; excluded because a tree failed to compile them or lacked them: B0 0, OLD 332, now 344.

## Headline

* Repair events: **100% fewer** than the baseline (3368124 -> 11729). Repairs still applied: 0% of the baseline.
* Compiles touched by repairs (apps): 96% fewer (66096 -> 2709).
* Repair-free compiles (fully bound at AST build): 70.9% now, 6.4% at the baseline.

## Trees

| | B0 | OLD | now |
|---|---:|---:|---:|
| revision | d233e20f Add DCC_BIND_STATS counters and the bind-stats census (B0) | d10751b6 Take the fix of BUG-351 out and record it as open | 2b29d127 Accept a comma expression with a float result as a value (BUG-359) |
| repair events | 3368124 | 26403 | 11729 |
| change vs baseline | +0% | -99% | -100% |
| apps (compiles touched, summed over keys) | 66096 | 5674 | 2709 |
| repair-free compiles | 273 / 4261 (6.4%) | 2390 / 4261 (56.1%) | 3019 / 4261 (70.9%) |
| compile failures (whole census) | 87 | 54 | 55 |

## By repair family (events)

| | B0 | OLD | now |
|---|---:|---:|---:|
| A | 2137159 (+0%) | 8708 (-100%) | 8714 (-100%) |
| D | 142015 (+0%) | 2683 (-98%) | 0 (-100%) |
| M | 687635 (+0%) | 14880 (-98%) | 2883 (-100%) |
| MX | 267 (+0%) | 132 (-51%) | 132 (-51%) |
| P | 401048 (+0%) | 0 (-100%) | 0 (-100%) |

## Repair-free compiles by corpus group

| | B0 | OLD | now |
|---|---:|---:|---:|
| extended | 201 / 609 (33.0%) | 552 / 609 (90.6%) | 579 / 609 (95.1%) |
| fuzz-BLK1 | 0 / 597 (0.0%) | 0 / 597 (0.0%) | 133 / 597 (22.3%) |
| fuzz-BLK2 | 0 / 600 (0.0%) | 0 / 600 (0.0%) | 149 / 600 (24.8%) |
| tests | 72 / 2455 (2.9%) | 1838 / 2455 (74.9%) | 2158 / 2455 (87.9%) |

## Movement of the baseline keys (now vs B0)

| keys | count |
|---|---:|
| zero events now | 48 |
| down 90% or more | 10 |
| down 50-90% | 0 |
| down 10-50% | 3 |
| within 10% | 6 |
| up more than 10% | 0 |

## Largest repairs still applied (now)

| key | events now | baseline | change | compiles touched |
|---|---:|---:|---:|---:|
| `A5.ident_type_int` | 3045 | 1163075 | -100% | 177 |
| `A1.ident_hidden` | 3034 | 167496 | -98% | 316 |
| `A1.hidden_sym` | 1522 | 40557 | -96% | 351 |
| `M2.retype_load` | 1056 | 1086 | -3% | 495 |
| `M2.retype_store` | 864 | 864 | +0% | 333 |
| `M2.merge_to_load` | 513 | 513 | +0% | 414 |
| `A10.block_enum_value` | 379 | 435 | -13% | 21 |
| `M2.declared_constant` | 366 | 372 | -2% | 288 |
| `A12.call_result_int` | 333 | 474 | -30% | 27 |
| `A2.deferred_types_binary` | 183 | 200703 | -100% | 42 |
| `A2.base_unresolved` | 160 | 266760 | -100% | 45 |
| `MX.struct_unary_elide` | 114 | 207 | -45% | 102 |
| `A10.block_enum_shadowed` | 42 | 45 | -7% | 9 |
| `M4.infer_pointee` | 36 | 10951 | -100% | 30 |
| `M5.index_stride` | 33 | 1677 | -98% | 27 |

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
