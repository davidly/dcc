# AST-builder coverage: late-binding repairs after parsing

Baseline `B0`; compared: `preKV2`, `now`. 76 counter keys known to the baseline.
Corpus: the 4261 compiles (file x configuration) that every tree produced; excluded because a tree failed to compile them or lacked them: B0 0, preKV2 35, now 35.

## Headline

* Repair events: **30% fewer** than the baseline (3460453 -> 2419076). Repairs still applied: 70% of the baseline.
* Compiles touched by repairs (apps): 14% fewer (70103 -> 60625).
* Repair-free compiles (fully bound at AST build): 6.4% now, 6.4% at the baseline.

## Trees

| | B0 | preKV2 | now |
|---|---:|---:|---:|
| revision | d233e20f Add DCC_BIND_STATS counters and the bind-stats census (B0) | 7dcaa282 Add the dormant digest-gated kernel view for the exact kernels (KV1) | e43ab266 Resolve uses before a later same-name local to the outer symbol |
| repair events | 3460453 | 2915095 | 2419076 |
| change vs baseline | +0% | -16% | -30% |
| apps (compiles touched, summed over keys) | 70103 | 70134 | 60625 |
| repair-free compiles | 273 / 4261 (6.4%) | 273 / 4261 (6.4%) | 273 / 4261 (6.4%) |
| compile failures (whole census) | 87 | 54 | 54 |

## By repair family (events)

| | B0 | preKV2 | now |
|---|---:|---:|---:|
| A | 2137159 (+0%) | 1668121 (-22%) | 1355243 (-37%) |
| D | 142015 (+0%) | 142174 (+0%) | 59747 (-58%) |
| M | 779964 (+0%) | 784498 (+1%) | 683844 (-12%) |
| MX | 267 (+0%) | 267 (+0%) | 207 (-22%) |
| P | 401048 (+0%) | 320035 (-20%) | 320035 (-20%) |

## Repair-free compiles by corpus group

| | B0 | preKV2 | now |
|---|---:|---:|---:|
| extended | 201 / 609 (33.0%) | 201 / 609 (33.0%) | 201 / 609 (33.0%) |
| fuzz-BLK1 | 0 / 597 (0.0%) | 0 / 597 (0.0%) | 0 / 597 (0.0%) |
| fuzz-BLK2 | 0 / 600 (0.0%) | 0 / 600 (0.0%) | 0 / 600 (0.0%) |
| tests | 72 / 2455 (2.9%) | 72 / 2455 (2.9%) | 72 / 2455 (2.9%) |

## Movement of the baseline keys (now vs B0)

| keys | count |
|---|---:|
| zero events now | 2 |
| down 90% or more | 6 |
| down 50-90% | 14 |
| down 10-50% | 21 |
| within 10% | 25 |
| up more than 10% | 1 |

## Largest repairs still applied (now)

| key | events now | baseline | change | compiles touched |
|---|---:|---:|---:|---:|
| `A5.ident_type_int` | 711190 | 1163075 | -39% | 3417 |
| `M2.retype_untyped` | 316625 | 395703 | -20% | 3658 |
| `A2.base_unresolved` | 197310 | 266760 | -26% | 2986 |
| `M2.retype_address` | 189444 | 189441 | +0% | 2283 |
| `P2.block_probe` | 150968 | 226452 | -33% | 1960 |
| `A7.peek_differs` | 123473 | 156652 | -21% | 1830 |
| `A2.deferred_types_binary` | 117642 | 200703 | -41% | 2845 |
| `A1.ident_hidden` | 104045 | 167496 | -38% | 1275 |
| `M1.alias_noted` | 81158 | 81149 | +0% | 2008 |
| `P2.block_probe_mir` | 75484 | 75484 | +0% | 1960 |
| `P3.decl_preserved` | 63595 | 63595 | +0% | 1876 |
| `D.sizeof` | 44991 | 45018 | -0% | 1627 |
| `A1.mir_ident_symbol_hidden` | 38580 | 59268 | -35% | 1266 |
| `A1.hidden_sym` | 27570 | 40557 | -32% | 1281 |
| `M5.array_subscript` | 21077 | 21080 | -0% | 2569 |

## How to read this

* The numbers count late-binding repairs that still fire after parsing (`scripts/bind-stats.py`, DCC_BIND_STATS), not source constructs. The share the AST build now handles is the fall in repair events and in compiles touched.
* Only counter keys the baseline knows are counted, so counters added later for new machinery do not hide progress.
* A* counters count every expression rebuild, so event totals overstate applications; use the apps rows for the steadier view. Repair-free compiles is the strictest measure: one repair anywhere in a compile removes it.
* Deleting a repair is only safe once its counter is zero on the census and on every fuzz window.
