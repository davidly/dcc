# Brief: S3p7i (Sonnet implementation batch): the neutral prerequisites of the identifier flip + regression tests that pass before AND after it

The identifier flip (`ast_ident_symbol` returning the record's true Sym, S3p7a) needs four small, flip-independent fixes and a set of block-scope regression tests. This batch lands them on the PARENT, byte-neutral, so the later flip commit (KV2) is only the flip itself, the kernel views and the documented rows. ONE commit.

## How to use this brief

1. Read `~/dcc-plan/worker-template.md` IN FULL (standing rules, tool list, report format). Substitute:
   * `{{BATCH}}` = `S3p7i`; `{{TITLE}}` = "flip prerequisites: bind-overlay view symbols, hidden-global ident, assign-destination guard, block-scope regression tests"; `{{TYPE}}` = `identity` for the compiler change (output byte-identical on every existing file); the NEW tests add rows only.
   * `{{WT}}` = `/home/dave/dcc-wt/s3p7i` (created by the orchestrator, clean, branch `bind/S3p7i`, based on `main` = `0d77ec67`; NOT built yet: `python3 scripts/build-dcc.py --skip-debug-host --jobs 4`).
   * `{{BASE}}` = `0d77ec67`. Parent worktree for RG/oracle/timing: `/home/dave/dcc-wt/s3p7g-base` (main `0d77ec67`, built, frozen, read only). FLIP reference compiler (flip ON, scratch, never edit, built): `/home/dave/dcc-wt/s3p7g-flip` (its compiler binary is `./dcc` in that tree root, like every worktree; `build/` holds objects only).
   * `{{FOCUS}}` = `tblkword,tfuzzcl3,tfuzzscp,tblkptr,tblkcnv,tenumshd,tfuzzblk,tfuzzclo`. `{{FUZZ}}` = `BLK1,BLK2,FRONT`. `{{TESTS}}` = the new tests (8.3 names, see Deliverables). `{{BUGRANGE}}` = not used. `{{KNOWN}}` = none. `{{CORRECTIONS}}` = this section.
2. This is NOT an AST-binding deletion batch. In the template ignore "read plan sections" and rule 1's deletion text. Read instead IN FULL: `~/dcc-plan/reports/S3p7a.md` (root causes Q1, minimal fixes Q2, plan Q7) and skim `~/dcc-plan/reports/S3p7b.md` / `S3p7e.md` Q1 for the later developments. The scratch prototype diff is `~/dcc-plan/probe/S3p7a/s7a.patch` (has bisect scaffolding: do NOT copy its knobs) and the flip's neutral pieces are visible in `~/dcc-plan/probe/S3p7e/flip.patch` (10 KB, applies to main).
3. No dead code (deadcode <= 103). Gap tracking: `~/dcc-plan/gaps/S3p7ix<N>.c` (N 430-439).

## The change (decided; do not redesign)

Only the NEUTRAL pieces of `flip.patch` (everything that does not call the flip, `s3p1_ident_use` or `s3p1_ident_sym`):

* `is_view` on `struct Sym` (`dcc.h`): the block-local Sym produced by the bind overlay (`decl_fill_sym_view`, `dcc_declarator.c` ~710) carries the type but has no frame slot (offset 0). Set `s->is_view = 1` there; `mir_object_eligible` (`dcc_mir.c` ~1057) returns 0 for a view. Check every other place that reads a view Sym's `offset`/`storage` directly (`grep -n "is_view\|decl_fill_sym_view"`, the callers of `decl_fill_sym_view`): the S3p7a plan item 5 names the risk (a view reaching a direct `n->sym->offset` consumer, `mir_get_object` on views, `n->sym` lifetime vs `locals[]` truncation). Add the guard wherever a view could be mistaken for a real object once the flip makes `n->sym` a view; document in a short comment.
* F2: `mir_ident_symbol` (`dcc_mir.c` ~1797), hidden-global branch: when `node->hidden_sym != NULL && symbol == node->hidden_sym`, return `node->sym` if it is non-NULL and its name equals the identifier name, else NULL (the parent returns NULL always and records `A1.mir_ident_symbol_hidden`; keep the stat if it still fires for the NULL return; remove it only if provably dead).
* Assignment-destination guard (`dcc_mir.c` ~5332, AST_ASSIGN of a struct from a call): `destination_symbol` uses `node->a->sym` only when it is not a view, otherwise `find_sym`.
* NOT in this batch: `s3p1_ident_use`, `s3p1_ident_sym`, the `p_primary`/`ast_ident_symbol` edits, `mir_file_io_instruction_metadata` tolerance, the kernel view, any `DCC_S7B*` env knob. Those belong to KV2.
* Neutrality: S3p7a's measurement (mode 5 = these fixes with flip and USE off) was byte-identical on 5687/5687 files. Re-prove on the current main: `rgsplit.py` identical.

## Tests (the point of this batch)

The seven failures the flip exposed (S3p7a Q1) all have a function-level twin that is correct on the parent AND on the flip, and a block-scope form that is correct on the parent and, without the fixes above plus USE, wrong on the flip. Land regression tests for them NOW so the flip batch has them as guards:

* From `~/dcc-plan/probe/S3p7a/` : `r1.c`, `r3.c`..`r9.c`, `lx.c`, `tv.c` (and `rep/`). Consolidate into focused 8.3-named tests under `tests/` (the plan suggested `tblkfcn`, `tcommbk`, `tvarshd2`, `tlocext2`, `tfzblkp`, `tfzcl3b`, `tfzscp2`, `tppasg2`; fewer, larger files are fine; check every name is free and CP/M 8.3). Each test: block-scope forms of the bug classes: a block local of a narrow type in a constant-folded/compare context (tblfcons class), comma / `++` on a block local (tcommapd class), a shadowing block local (tvarshd), an extern block local (locext), a block-local pointer used for element stride/deref width (tfuzzblk/cl3/cl4 class), K&R / pointer assign through a block local (tppasgn class), a hidden global under a block local, `*(u1+3)` stride (tfuzzscp class). Print checksums so a wrong width, stride or extension changes the output.
* Expected output `tests/baselines/<name>.txt` comes from clang under ASan/UBSan (`~/dcc-plan/bin/chk.sh`, which leaves it as `expected` in its work dir; template rule 4). Append one perf row per new test (appended rows only; never edit existing rows of `tests/perf_baselines.csv`).
* REQUIRED evidence that the tests have teeth: each new test must (a) PASS on the parent `s3p7g-base` and on this tree, and (b) PASS on the flip reference compiler `s3p7g-flip` (it contains flip + USE + these fixes); and report whether any of the tests FAIL on the flip reference with the fixes reverted (the `s7a.patch` bisect notes show which fix each repro needs; a test that no fix change can fail is weak: say so in the report and strengthen it). Do not try to build a second flip tree: reason from the S3p7a table and, where cheap, run the repro through `s3p7g-flip` with `DCC_S7B=<mode>` (read `dcc_s3p1.c` in that tree: bit 1 disables the flip, bit 4 disables USE).
* Add the new test names to whatever list `runall.py`/`scripts/tests` uses to discover tests (check how an existing recent test was added: `git log -3 --stat -- tests/tfldcnv.c`).

## Docs

One short paragraph in `docs/docs/en/appendix/00-architecture.md` (or the file that describes the bind overlay / `Sym` views: grep `decl_fill_sym_view`, `bind overlay`) on `is_view`: what it means and that `mir_object_eligible` / the assignment-destination guard treat a view as having no frame slot. CHANGELOG: follow the repository convention (`git log -5 -- CHANGELOG.md`).

## Proof (splitters only, template rule 5)

`python3 ~/dcc-plan/bin/prove.py /home/dave/dcc-wt/s3p7i /home/dave/dcc-wt/s3p7g-base S3p7i --type identity --focus <FOCUS> --fuzz BLK1,BLK2,FRONT --extra /home/dave/dcc-plan/probe/S3p7c/mut --deadcode`. Evidence from the final head: gate `full PASS` (0 regressing perf rows; the new rows are appended); `rgsplit.py` over tests (minus the new files) + `~/dcc-plan/probe/S3p1/cr`, `cr2`, `cr3`, `cr4`, `S3p3a/cr`, `S3p6a/cr`, `S3p7c/mut`, `S3p7c/neg`, `S3p7d/gen` identical to `s3p7g-base` in every mode; `oraclesplit.py` over tests + the same extras REGRESSION 0 (default,nonarrow,nopeep); `sansplit.py` clean; `timesplit.py --tests` <= 1.05; fuzz tallies equal the parent's (`fuzzsplit.py /home/dave/dcc-wt/s3p7g-base S3p7i-par BLK1 BLK2 FRONT`; prove.py's tally gap = 51 frontend programs is known, do not edit the tool); `verify-batch.py check ... --deadcode` OK.

## Traps

* A view Sym reaching `n->sym->offset` consumers is exactly what the struct skip in the flip's USE patched over; make the guards robust, not just the three listed sites (grep `->sym->offset`, `->sym->storage`, `s3p1_reader_local`, `ast_bound_decl`).
* pg02000.c times out in rgsplit on loaded hosts and gives false DIFFs: confirm alone. tc89c2 reads clock(): its cycles are noise.
* Local build jobs <= 4, local test processes <= 4; heavy work only through the splitters; `python3 ~/dcc-plan/bin/hosts-status.py` first (two other workers, S3p7g1 and KV1, share the hosts). Never `--hosts`; never touch `~/GitHub/dcc`, `~/dcc-sync`, ntvcm, `.vscode/settings.json`, `.github/copilot/`, or the trees `s3p7g1`, `kv1`, `s3p7g-*`, `s3p7h-*` (read only). Edit/create tools only for files (no `sed -i`, heredocs, `echo >`, `tee`, `cp`/`mv` of data files, python/node writers). Context 200k; at about 75% commit a `WIP:` and write the handoff (template rule 8).

## Report

`~/dcc-plan/reports/S3p7i.md` per the template, plus: the table (test x {parent, flip reference, flip reference with a fix reverted if measured}), the guard audit (every direct view-Sym consumer examined), the rg identity numbers. Final message at most 150 words starting with `DONE|BLOCKED|HANDOFF S3p7i branch=bind/S3p7i head=<sha> full-gate=PASS@<sha>|FAIL fuzz=<tallies> perf-rows-changed=0`.
