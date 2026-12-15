VERDICT: NON-BLOCKING ONLY

Review of `bind/S3p7g1` head `24f6aea5` (parent `0d77ec67`), `mir_fold_wide_add_extensions` = normalization pass 12.
Reviewer worktrees: `/home/dave/dcc-wt/cr-s3p7g1` (24f6aea5, built, clean) and `/home/dave/dcc-wt/cr-s3p7g1-base` (0d77ec67, built, clean);
oracle/rg parent = `/home/dave/dcc-wt/s3p7g-base`. Artefacts: `/home/dave/dcc-plan/probe/S3p7g1/cr/`.
Nothing from the previous (quota-cut) reviewer is cited as evidence; every number below was produced in this run.

## BLOCKING findings

None.

## What was covered

| # | Check | Corpus / size x modes | Result |
|---|-------|-----------------------|--------|
| 1 | clang oracle (`oraclesplit`, no `--hosts`, `default,nonarrow,nopeep`, `--keep-same-wrong`) | `genA` + `genB` (gencr.py, seeds 21/22): 800 files x 3 | all 2400 OK, REGRESSION 0, SAME-WRONG 0, DIFF-WRONG 0, MODEDIV 0 (`oracleA.log`) |
| 1 | same | `g2A` + `g2B` (my `gencr2.py` random expression trees, seeds 31/32): 800 files x 3 | all 2400 OK, 0 REGRESSION (`oracleB.log`) |
| 1 | same | `gen3` + `gen4` (400 + 400, old gencr) x 3 | all 2400 OK, 0 REGRESSION (rows of `oracleC` tsv for these two dirs) |
| 1 | same | `g2C` + `g2D` (gencr2 with n16/cmp/eq/land/lor/lnot/tern16/n16neg left-operand kinds, same-cast compares): 800 files x 3 | all 2400 OK, 0 REGRESSION, 0 SAME-WRONG (`oracleD.log`) |
| 1 | `DCC_MIR_CACHE_VERIFY=1` branch compile | 100 gencr2 files | no abort, no stderr |
| 1 | fold actually fires in the corpus | 28/28 sampled generated files have a smaller `.mac` on the branch; rgsplit below: 710 files change | yes |
| 3 | `rgsplit` plain / `-g` / `-gline` / `-fno-narrow`, `--leak-check --stats`, branch vs `s3p7g-base` | tests + diagnostics + mir-clobber + `probe/S3p7c/mut` + `probe/S3p7d/gen` + `genA` + `g2C`: 4378 files x 4 modes | `-g`: 4378/4378 identical, net +0 lines. plain: 710 differ, all `.mac` only, 0 larger / 710 smaller, net -23923 lines. `-fno-narrow`: 710 `.mac`, 0 larger, net -23923. `-gline`: 710 `.mac`, 0 larger, net -36363. No `out`/`err`/`rc` DIFF in any mode, rc distribution identical to parent, 0 LEAK (`rgA.log`). The only repo tests whose output changes are `tests/tfldadd.c` and `tests/tcastasg.c`. |
| 3 | size / cycle, `dccmake` + `ntvcm -p`, branch vs parent, peep and nopeep | 180 files (g2C 120 + genA 60) and 200 files (g2D 150 + genB 50): 380 programs x 2 | LARGER 0, SLOWER 0 in all four runs. 180 files: peep 113 smaller / 159 faster (3224192->3206784 bytes, 1397973297->1392920460 cycles), nopeep 111 / 159 (3400064->3382144, 1473771088->1468495878). 200 files: peep 121 / 176 (3589504->3571968, 1559383192->1553786602), nopeep 121 / 176 (3788672->3769472, 1645083958->1639226988) (`sz3.log`, `sz4.log`) |
| 3 | `runall.py --mode full --apps tcastasg` (peep + nopeep, perf gate) | 1 app | output matches baseline; perf passed. Measured 65428/65861 cycles vs CSV 65580/66013 (faster), size 3584/3712 unchanged |
| 3 | compile time, user+sys CPU, min of 5, branch / parent | 3 generated/tests files + `a1`, `attnc11`, `cobint` x {default, `-fno-narrow`} | ratio 0.76 to 1.10 (noise level on a loaded host), nowhere near 3x |
| - | sanitizer (`sansplit`, ASan+UBSan build of the branch, local only because mint and bee were busy with another batch, 4 jobs) | `genA` + `g2C` + `g2D`: 1200 files x {plain, `-fno-narrow`, `-gline`} = 3600 compiles | `SAN PASS`, no finding (`sanA.log`) |
| - | dead code (`bin/deadcode.sh`, both trees) | `src/dcc` | parent 103 entries, branch 103 entries, outputs byte-identical (`dead-b2.txt`, `dead-c2.txt`); limit 103 not exceeded |

Generated shapes (gencr.py and gencr2.py): sources u16/i16/u8/i8/char, signed and unsigned 32-bit results, explicit casts and implicit
conversions, left operand = product / call result / shift / `/` / `%` / `-` / table, struct, pointer and volatile loads / 16-bit
arithmetic / ternary / compare / `&&` `||` `!`, function scope and nested block scope, `return`, `+` chains, compound `acc += (long)x`
in for/while/do loops, if/else and `?:` arms, switch, goto/label crossings, two-use left operands, call arguments, call in the right
operand's definition, values 0, 1, 0x7FFF, 0x8000, 0xFFFF and negatives. Item 5 (anything that makes dcc or clang differ on valid code):
none found. I did not chase the worker's BLK1 INVALID 1/ok 161 difference.

## Item 2: code analysis (no bug found)

- `mir_fold_wide_add_extensions` takes a conversion only through `mir_implicit_conversion_site(i, 1)`, which requires the conversion
  result to have exactly one use (`mir_value_use_count(found->dst) == 1`), a plain integer type (no bool, float, pointer, bit-field,
  volatile or object-tagged access), a non-constant source and, for a 1-byte source, a normalized byte. The fold itself additionally
  requires a 2-byte source, a 4-byte plain-integer computation (so no float add), a single-use MIR_BINARY/MIR_CALL left operand and
  that the conversion directly follows the left operand with only NOPs on either side. The conversion source is therefore read at the
  add instead of at the conversion with nothing in between that could change it.
- `--i` after `mir_remove_instruction` is right: the add moves to `i-1` and the old `i+1` is re-examined as the next loop index.
- Instruction indices stored elsewhere: `word_divmod_partner` (a field of the instruction, shifted by the remove), `debug_events[].point`,
  `declaration_placeholders` and `declaration_scope_ends` are all shifted by `mir_remove_instruction`, the same routine pass 11 uses.
  Jumps use label ids. `successors[]` is recomputed by `mir_verify_and_dump()` before candidate selection. The pass is skipped for
  `-g` (`opt_debug`), which is why `-g` output is byte-identical.
- The use cache: `mir_invalidate_use_cache()` after each mutation (the same pattern as `mir_scan_implicit_conversions`);
  `DCC_MIR_CACHE_VERIFY=1` reported no mismatch.
- Rejection path in `mir_end_function`: adoption needs `mir_verify_and_dump() && mir_try_generated_candidate &&
  mir_normalized_alternative_dominates && mir_generated_stream_is_better`; otherwise the saved `mir.count`, instructions, debug points
  and declaration points are restored and re-verified. In `tests/tfldadd.c` the shapes `shl_u16`, `chain`, `elem_*`, `member*`,
  `call_s16`, `two_uses` and `byte_r` come out byte-identical to the parent, i.e. the fold does not match them or the guard
  rejects it, as designed.

## Item 4: tests, baseline, perf row, docs

- `tests/tfldadd.c` correctness: compiled and run against clang under ASan/UBSan with `chk.sh`, SAME on the branch AND on the parent in
  peep and nopeep (so it differs only in codegen, as intended).
- `tests/baselines/tfldadd.txt` is byte-identical to the clang ASan/UBSan output. Correct.
- `scripts/tests/test_s3p7f1.py::test_widening_folds_into_long_add` FAILS on the parent (both flag sets: the product is parked in `(ix-`
  slots and `inc de` appears) and PASSES on the branch. I ran it by importing the module with `ROOT`/`DCC` pointed at the parent's `dcc`
  (symlinked root). The other two tests in the file pass on both trees.
- Perf row `"tfldadd","1581524","1594857","13184","13568"`: regenerated with `runall.py --mode full --apps tfldadd --update-perf-baseline`
  into a copy of the CSV; peep 1581524 cycles / 13184 bytes and nopeep 1594857 / 13568 reproduce exactly and every other row is
  unchanged (796 rows compared). The repo diff adds exactly one row (sorted position preserved, no existing row changed).
- Docs (`src/dcc/README.md`, `docs/docs/en/appendix/00-architecture.md`) match the code (pass 12, gated by
  `mir_normalized_alternative_dominates` and `mir_generated_stream_is_better`).

## Non-blocking findings

1. **`tests/tfldadd.c` header comment overclaims.** It says a product, a shift, a call result or an earlier add is folded. Per function
   (fs_/bs_ twins) only `mul_u16`, `mul_s16`, `mul_sk`, `mul_sx` and `call_u16` change codegen versus the parent (e.g. `fs_mul_u16`
   38 -> 28 lines); `shl_u16`, `chain`, `call_s16`, `elem_*`, `member*`, `two_uses` and `byte_r` are byte-identical to the parent. So the
   test checks correctness for those shapes but does not exercise the fold, and the only codegen assertion is in `test_s3p7f1.py`
   (one unsigned shape, two flag sets). Reword the comment or add shapes that really fold.
2. **`tests/perf_baselines.csv` ceiling for `tcastasg` is stale.** The branch makes `tcastasg` 152 cycles faster in both modes
   (CSV 65580/66013, measured 65428/65861, size unchanged). Harmless because the gate only rejects increases, but the improvement is
   not recorded and the app has 152 cycles of slack before a real regression would be noticed. (Not changed here: the brief forbids
   touching the CSV.)

## New parent bugs

None. The only SAME-WRONG results I saw (136 files in my own first `g2C`/`g2D` corpus) were a generator bug: a compare mixing
`(uint16_t)` and `(int16_t)` operands, which the 32-bit-int host promotes differently from dcc's 16-bit int (dcc is right). I fixed the
generator, regenerated, and the rerun (`oracleD`) has 0 SAME-WRONG. No gap file was written to `/home/dave/dcc-plan/gaps/`.

## Not covered

- BLK1 INVALID 1/ok 161 fuzz difference (not chased, per the brief).
- `oraclesplit --tests`, mint/bee for sansplit (hosts were busy; local 4-job run instead), and the 3x compile-time check used a
  min-of-5 CPU-time measurement on 12 file/flag combinations on the local host rather than `timesplit.py`.
