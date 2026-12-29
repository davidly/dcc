# Dead code cleared out

Parent: 55364f3b (main). Commit: d7045a27 (branch `s6-deadcode`), 20 files, 41 lines added, 2194 removed.

**The compiler no longer contains code that nothing reaches, and every program compiles exactly as before.** The dead-code limit goes
from 103 to 2.

## The three optimizer passes
They were finished and tested by host tests, but no compile called them.

| Pass | What it did |
|---|---|
| `mir_eliminate_common_block_expressions`, `mir_eliminate_common_region_expressions` | computed an expression once that occurs twice in a block or a region |
| `mir_value_number_global_field_loads` | removed a second load of the same field of a global |
| `mir_forward_immediate_phi_returns` | returned each side of a conditional directly instead of merging the values first |

To bring one back: `git show 55364f3b:src/dcc/dcc_mir.c` has all of them, and `git show 55364f3b:tests/host/mir_verify.c` their tests. They would need
their own measurements, because exact kernels depend on the shape of the instructions.

## The rest
- About 60 functions that only a host test for their default value called, and 34 variables that were written and never read.
- `deadcode.sh` listed live functions as dead when the linker had merged their string constants. It no longer does.
- Two entries stay, because useful host tests need them: `mir_stream_read` and `mir_spilled_cfg_uses_exact_semantic_kernel`.

Code that is reachable but redundant stays until the migration step that replaces it: the late repairs and the exact kernels.

## Checks
| Check on d7045a27 | Result |
|---|---|
| Proof | PASS 9/9: gate, output identical for 1139 files in 5 option sets, also with the binding audit, and for 362 probes; dead code 2 (limit 2) |
| Fuzz | BLK1 181 ok, 19 limit-only; BLK2 188 ok, 12 limit-only; FLT 118 ok, 2 invalid; FRONT 34 ok, as before |
| Sanitizers | PASS, 6004 compiles, on 565c9ef5, which differs only in two unused variables |
| Compile scaling | the same as the parent |
| Review | NON-BLOCKING ONLY |

## From the review, for the next part
- Two pieces of live code lost their direct host test; the suite still notices faults in them.
- A few comments and two documents still name removed code or the old limit.
- Some more state is written and never read, which `deadcode.sh` cannot see.
