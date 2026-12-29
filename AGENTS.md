# Reviewing dcc and dccpeep changes

Before finishing a compiler or optimizer change, check whether doubling the
input could quadruple the work. Name the growing quantity (instructions,
values, blocks, labels, or matches) and include the cost of helpers called
inside loops. A pass with one visible loop can still be quadratic.

- Look for a whole-function scan per instruction, a linear duplicate search
  per edge, repeated array shifts, or a cache rebuilt after each rewrite.
  Count work across fixed-point iterations as well as within one pass.
- In `dccpeep`, an edit invalidates analysis. The old signed-comparison
  fold rebuilt liveness 300 times on `tests/tcapblk.c`. Where independent
  edits preserve the live inputs and outputs, collect matches before editing
  and apply them backwards. Recompute analysis when edits can affect later
  decisions. Preserve register, flag, control-flow and debug metadata checks.
- In MIR, consider indexing repeated queries and processing only newly
  live values. Account for memory growth and cache invalidation. If a
  quadratic result is intrinsic, document the bound or measured tradeoff.

For changes that touch a hot path, rebuild the tools and run
`python3 scripts/check-compile-scaling.py` before and after on the same host.
It times the compiler and optimizer separately. Investigate repeated growth
near 4× per doubling. Confirm with a profile or counts of scans, rebuilds,
or edge visits. Add a workload shaped like the changed pass if the probes
do not exercise it. Prefer deterministic work counts for regression tests.

Check correctness with `scripts/rpy.sh` or `scripts\rpy.bat`. The suite's
cycle and size checks measure generated programs. A passing suite or a
longer timeout alone cannot establish that host compilation scales well.

# Before pushing

Run the full `python3 scripts/prepush.py` suite from the repository root
on the exact changes you intend to push. Push only after it passes.
If a step fails, investigate the failure and rerun the full suite after
fixing it. If you cannot complete validation, report the blocker and
leave the changes unpushed.
