# AST-builder coverage: late-binding repairs after parsing

Baseline `B0`; compared: `S6a`, `now`. 74 counter keys known to the baseline.
Corpus: the 4261 compiles (file x configuration) that every tree produced; excluded because a tree failed to compile them or lacked them: B0 0, S6a 239, now 290.

## Headline

* Repair events: **99% fewer** than the baseline (3368124 -> 26403). Repairs still applied: 1% of the baseline.
* Compiles touched by repairs (apps): 91% fewer (66096 -> 5674).
* Repair-free compiles (fully bound at AST build): 56.1% now, 6.4% at the baseline.

## Trees

| | B0 | S6a | now |
|---|---:|---:|---:|
| revision | d233e20f Add DCC_BIND_STATS counters and the bind-stats census (B0) | d60dccc3 Record seven older bugs found settling sizeof (BUG-295, 297 to 302) | f8f9fe2d Record a compound literal under a constant sizeof (BUG-315) |
| repair events | 3368124 | 82224 | 26403 |
| change vs baseline | +0% | -98% | -99% |
| apps (compiles touched, summed over keys) | 66096 | 8928 | 5674 |
| repair-free compiles | 273 / 4261 (6.4%) | 2112 / 4261 (49.6%) | 2390 / 4261 (56.1%) |
| compile failures (whole census) | 87 | 55 | 54 |

## By repair family (events)

| | B0 | S6a | now |
|---|---:|---:|---:|
| A | 2137159 (+0%) | 8628 (-100%) | 8708 (-100%) |
| D | 142015 (+0%) | 47557 (-67%) | 2683 (-98%) |
| M | 687635 (+0%) | 25907 (-96%) | 14880 (-98%) |
| MX | 267 (+0%) | 132 (-51%) | 132 (-51%) |
| P | 401048 (+0%) | 0 (-100%) | 0 (-100%) |

## Repair-free compiles by corpus group

| | B0 | S6a | now |
|---|---:|---:|---:|
| extended | 201 / 609 (33.0%) | 528 / 609 (86.7%) | 552 / 609 (90.6%) |
| fuzz-BLK1 | 0 / 597 (0.0%) | 0 / 597 (0.0%) | 0 / 597 (0.0%) |
| fuzz-BLK2 | 0 / 600 (0.0%) | 0 / 600 (0.0%) | 0 / 600 (0.0%) |
| tests | 72 / 2455 (2.9%) | 1584 / 2455 (64.5%) | 1838 / 2455 (74.9%) |

## Movement of the baseline keys (now vs B0)

| keys | count |
|---|---:|
| zero events now | 40 |
| down 90% or more | 16 |
| down 50-90% | 1 |
| down 10-50% | 3 |
| within 10% | 7 |
| up more than 10% | 0 |

## Largest repairs still applied (now)

| key | events now | baseline | change | compiles touched |
|---|---:|---:|---:|---:|
| `M6.binary_types` | 11787 | 13008 | -9% | 1581 |
| `A5.ident_type_int` | 3039 | 1163075 | -100% | 177 |
| `A1.ident_hidden` | 3034 | 167496 | -98% | 316 |
| `D.incdec_type` | 2428 | 17175 | -86% | 1051 |
| `A1.hidden_sym` | 1522 | 40557 | -96% | 351 |
| `M2.retype_load` | 1056 | 1086 | -3% | 495 |
| `M2.retype_store` | 864 | 864 | +0% | 333 |
| `M2.merge_to_load` | 513 | 513 | +0% | 414 |
| `A10.block_enum_value` | 379 | 435 | -13% | 21 |
| `M2.declared_constant` | 366 | 372 | -2% | 288 |
| `A12.call_result_int` | 333 | 474 | -30% | 27 |
| `D.operand_types` | 252 | 75485 | -100% | 123 |
| `A2.deferred_types_binary` | 183 | 200703 | -100% | 42 |
| `A2.base_unresolved` | 160 | 266760 | -100% | 45 |
| `MX.struct_unary_elide` | 114 | 207 | -45% | 102 |

## Bookkeeping (not repairs, in none of the numbers above): events / compiles touched

| | B0 | S6a | now |
|---|---:|---:|---:|
| `M1.alias_noted` | 81149 / 2008 | 81158 / 2008 | 81158 / 2008 |
| `M1.alias_rewrite` | 11180 / 1999 | 11231 / 1999 | 11231 / 1999 |

## How to read this

* The numbers count late-binding repairs that still fire after parsing (`scripts/bind-stats.py`, DCC_BIND_STATS), not source constructs. The share the AST build now handles is the fall in repair events and in compiles touched.
* Only counter keys the baseline knows are counted, so counters added later for new machinery do not hide progress.
* A* counters count every expression rebuild, so event totals overstate applications; use the apps rows for the steadier view. Repair-free compiles is the strictest measure: one repair anywhere in a compile removes it.
* Deleting a repair is only safe once its counter is zero on the census and on every fuzz window.
