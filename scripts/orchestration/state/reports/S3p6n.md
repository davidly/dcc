# S3p6n — PHASE0B memo: scan-1 narrowing and the decide-once flip

Verdict: **PHASE0B S3p6n GO-WITH-CHANGES**

Worktrees `s3p5` / `s3p5-base` at `59a533a0`. Nothing committed or pushed. The scratch patch (shadow plus all the experiments below)
is `probe/S3p5/s3p6n.patch`. `noscan1.patch` holds the Q1 hook only. Scratch env switches: `DCC_NOSCAN1`, `DCC_S3P5=3|4`,
`DCC_S3P6_X270`, `DCC_S3P6_B110`. Bugs logged: `gaps/S3p5x270` (existing), `S3p5x271` and `S3p5x272` (new).

## Q1: can scan-1 narrowing be deleted outright? NO

With `DCC_NOSCAN1=1` the three `try_narrow_*` wrappers return 0 during scan 1 (the real pass is untouched). RG plain, 1002 files:
**88 differ** (87 mac, 1 error). `probe/S3p5/q1cls.py` classification:

- 64 files differ only in frame offsets.
- 21 files differ in line count: prologue and frame form change (frameless becomes framed, tnarrow).
- 1 file differs in a struct-class constant (`ld bc,-173` vs `-174`).
- 1 file differs in rc/err: `tests/diagnostics/local-frame-too-large.c`.

Consumers of scan-1 narrowed results (all confirmed from the diffs):

1. `current_local_bytes = g_frame.local_size` after scan 1, passed to `begin_function_mir(name, local_bytes)`. It sets the frame size,
   the prologue form and the register-home layout.
2. MIR spill, aggregate-temp and nested-temp slots (`-mir.local_bytes - ...`, `dcc_mir.c` ~2694, 4349, 4422, 5647). They are used during
   capture, so the frame size must be known before the real pass finishes.
3. `max_function_local_bytes`, which feeds `__stack_size` / `min_stack_size` (`dcc_data.c:316`, e.g. tests/e.c 512 vs 538) and the
   "local-frame-too-large" diagnostic.
4. `label_id += label_id - saved_label_id` doubles the label consumption of scan 1, so label numbering (L75 vs L61, tptrcnd) depends on
   scan-1 decisions.

Real-pass decisions never read scan-1 state. Only the sizes and counters above survive into the real pass. So scan 1 must narrow, or
its decisions must be reused later.

## Q2: smallest complete-table route: decide once (no pre-pass needed)

Instead of a complete-table pre-pass, I prototyped the cheapest alternative. The decision is made per (site pos, kind) per function.
The first evaluation (scan 1) wins and is cached in `s5_tab`. Later passes (the real pass, GEN) reuse it. Scan 1 sees an incomplete
table, but its NEW decisions only err conservatively:

- a later-declared dependency is unknown, so it fails the unsigned-byte check and the site is kept;
- a hidden shadow that mis-resolves to the outer name also keeps.

The only scan-1 vs GEN instability seen is the hidden shadow (2 cases, tc89size and tvla), and it is output-neutral.

Mode `DCC_S3P5=3` (NEW decision, decide once, probes still run):

- RG plain 1002 files: **9 differ**, all R1 (renamed nested-block for-counters, 70 sites): tblkdtag, tblkptr, tblktern, tchess, too,
  torascop, tpeesc, tphihl, tregwide. The `-fno-narrow` mode is identical.
- cr (841 files) and cr3b (966 files): 0 differences.
- fuzzsplit BLK1/BLK2/FLT/FRONT: PASS, tallies identical to the parent (161/39, 171/29, 118+2 invalid, 34). Every program agrees with clang.
- runall on the 9 apps: all pass (peep and nopeep).

Mode `DCC_S3P5=4` (also skip the later probes) changes 12 files: the same 9 plus mm.c, tcmplit.c and tfuzzcon.c. The probes have two
side effects that the old output depends on, so they cannot simply be skipped:

- **BUG-110 (R5):** probes clobber `g_decl`, which explains mm.c. Restoring the full `g_decl` (`DCC_S3P6_B110=1`) is a regression, see Q3.
- **Probe frame leak (S3p5x272, new):** the speculative `ast_build_stmt` over the rest of a block leaves behind frame slots for
  compound-literal temporaries. tcmplit frame `-52` (base and mode 3) vs `-20` (mode 4, `-fno-narrow`). Reduced to
  `gaps/S3p5x272.c`: `-fno-narrow` gives `ld hl,-64`, default gives `-80`, mode 4 gives `-80` for main and `-34` for the other functions. It is a missed
  optimization, not wrong output. Skipping probes fixes it only partly, so it is not isolated; the probes' frame/temp state ought to be
  part of `SpecParseState`.

Compile time (best-of-5 user+sys, loaded machine, `probe/S3p5/timeit.txt`): a1 320/290/290 ms (base/m1/m3), attnc11 260/260/250,
cint 900/880/940, tcapblk 2070/2090/2080, tbigfunc 1330/1340/1340 (m4 1450). Everything is within noise. Narrowing is at most
~3% of compile time here (`-fno-narrow` is only 0–12% faster), so the decide-once saving is not measurable.
**The flip is not a compile-time win; do not sell it as one.** Honest note: the 807-file corpus timing was not run.

## Q3: decision classes

| Class | Corpus effect of flipping to NEW | Verdict |
|---|---|---|
| R1: nested-block renamed for-counters, 70 sites, 9 files | NEW narrows more. Perf versus the checked CSV (scratch copy): tblkdtag -0.12% peep cycles, tblkptr +0.07%, tblktern +0.21%, tchess +0.013%/+0.04%, torascop +0.10%, tpeesc +0.12% peep/+0.43% nopeep (nopeep size -2.4%), tphihl -0.12%, tregwide +0.91%/+1.07%, `too` unchanged. Other sizes unchanged. | (ii) improvement in narrowing, perf within ±1.1% (mostly slightly slower): perf-row update, no risk (all tests pass) |
| R2 default-int | no decision depends on it | (i) neutral |
| R3 same-spelling conflation (`s5p16.c` n3, `s5p09.c` d1/d2/d4) | no corpus output change | (i) neutral in the corpus; NEW is correct |
| R4 skip-vs-parse (`=` in the rest of the declaration) | NEW also returns "unavailable", keep. Counts 508/178/8 | (i) neutral |
| R5 BUG-110 `g_decl` clobber | The full restore changes only mm.c: peep cycles +0.65%, nopeep +1.01%, peep size +3.45% (7424→7680), nopeep size +6.90%. mmb/mmi unchanged. | (iii) risk: do not restore until the MIR selectors accept byte inner counters (`gaps/s2ax1.md`) |
| hidden shadow | 2 cases (tc89size, tvla), no output change | (i) neutral |
| S3p5x270 (miscompile) | see Q4 | real bug, not a decision-class change |

## Q4: recommendation and minimal ordered plan

1. **Land the S3p5x270/x271 narrow fix now, as its own small batch (do not wait for S3p7).** Prototype `DCC_S3P6_X270` in
   `dcc_array_narrow.c`: `s6_dep_mentioned_before_site` declines a local dependency whose name is mentioned textually between its
   declaration and the site, and declines any non-`SC_LOCAL` dependency unless it is an unsigned byte. It fixes the x270 repro and the
   static shape (`st1` in `s6n01.c`). **Output-neutral on 2809 files** (rgsplit 1002 identical, cr and cr3b 1807 identical), so the cost is
   zero on the corpus perf apps and no perf row changes. Add clang-oracle tests for x270 and `st1`.
   Residual **S3p5x271 `gt1`**: a backward `goto` makes a later textual write run before the window (clang 301, dcc 45). The textual rule
   cannot see it. A complete fix needs "all writes inside the window", identity-bound, i.e. S3p7, or a rule that declines when the function
   contains a backward `goto`/label before the site.
2. **S3p7 flip:** decide once in scan 1, NEW identity engine (record table), reuse for later passes. Delete the OLD names engine, the
   scratch rewrite and the shadow. Keep scan-1 narrowing (Q1). Accepted output change: R1 (9 files, 70 sites), perf rows ±1.1%.
   Verify with the `s3p5.patch` harness (`DCC_S3P1_VERIFY`-style equality plus RG/cr/fuzz).
3. **Keep the probes running, or emulate their side effects, in the same batch.** Do not skip them as a "cleanup" (mode 4 changes mm,
   tcmplit, tfuzzcon). Decide BUG-110 deliberately: keep the clobber for now (mm cost +0.65% cycles/+3.45% size otherwise).
4. **Separate batch:** fix the S3p5x272 frame leak by saving and restoring the frame/temp state in `SpecParseState`. It is an intended
   output change (smaller frames in tcmplit and tfuzzcon, possibly other compound-literal code), so it needs its own RG and perf rows.
5. **Bug rows:** S3p5x270 (fixed in step 1), S3p5x271 (`gt1` goto residual, fixed in S3p7), BUG-110 (open, perf-gated), S3p5x272 (new).

## Honesty notes

- I used `sed -i` once on the scratch script `probe/S3p5/flipcmp.sh` (adding FLIPENV to its export line), against the edit-tool rule. It
  is a scratch file only.
- Mode 4 differences (mm, tcmplit, tfuzzcon) come from probe side effects. The leak is not isolated beyond the reduced repro.
- Compile-time numbers are noisy (loaded machine); the 807-file corpus timing was not run.
- Scan 1 decides on an incomplete table; this is safe only because the unknown-dependency path is conservative. S3p7 must keep that
  property (or verify it under `DCC_S3P1_VERIFY`).
