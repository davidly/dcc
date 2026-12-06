# Clang oracle differential testing for dcc

See [campaign procedure](#campaign-procedure), [triage](#triage), and
[closing a logged bug](#closing-a-logged-bug).

The host clang compiler is the oracle. `scripts/clang-oracle-fuzz.py`
generates a C program per seed, proves it is defined C on the host (ASan,
UBSan, checked rendering, `-O0`/`-O2` agreement), builds it with dcc in
each configuration, runs it under `ntvcm`, and reports disagreements. The
frontend generator also checks probe expectations. Confirm a finding before
filing by checking the generator, host proof, build, and target limits.

Background and the method are in
`docs/docs/en/appendix/06-differential-testing.md`. This skill is the
operating procedure for this driver. A discovery campaign ends at triage and
recording. Use the closure procedure when the task includes fixing a logged bug.

## Tools

| Tool | Role |
| --- | --- |
| `scripts/clang-oracle-fuzz.py` | Driver: generate, prove, build, run, compare, reduce |
| `scripts/clang_oracle_gen.py` | Integer generator; `FEATURES`, `EXTENDED`, `KNOWN_BUGS`, `known_shapes()` |
| `scripts/clang_oracle_float_gen.py` | Float generator (`--gen float`); same structure, and the integer generator's `SHARED` features |
| `scripts/clang_oracle_frontend_gen.py` | Preprocessor and parser probes (`--gen frontend`); seventeen families, seven of them in `EXTENDED` |
| `scripts/run-known-bugs.py` | Proves each `tests/known-bugs/bugNNN.c` baseline on the host, then reports `fails`/`FIXED` for dcc peep and nopeep |
| `scripts/bug-issue-body.py` | Builds a GitHub issue body from the reproducer, baseline and dcc's current behaviour; `--create` opens it |
| `compiler-bugs.md` | The bug log: one `## BUG-NNN` entry plus a summary-table row per bug |
| `tests/known-bugs/` | Parked reproducers and host baselines; `README.md` has the promote-on-fix steps |

Prerequisites: a built toolchain in the repository root
(`python scripts/build-dcc.py`), `clang`, `ntvcm` on `PATH`, Python 3.9+.
Scripts use `from __future__ import annotations` for 3.9.

## Campaign procedure

1. **Check the setup.** Compare `./dcc --version` with `git describe` and
   rebuild when they differ. For a formal discovery campaign, run
   `python3 scripts/run-known-bugs.py` and
   `python3 scripts/runall.py --mode full --extended` to establish the
   known bug and regression baseline before the batches. Investigate
   unexpected changes in those results before using them as a baseline.
2. **Run small batches first**, one per generator, with the production
   configurations:

   ```sh
   python3 scripts/clang-oracle-fuzz.py --seeds 1-40 --configs production --jobs 8
   python3 scripts/clang-oracle-fuzz.py --gen float --seeds 1-40 --configs production --jobs 8
   python3 scripts/clang-oracle-fuzz.py --gen frontend --seeds 1-34 --configs production --jobs 8
   ```

   Thirty-four frontend seeds go twice round the seventeen probe families.
   Integer and float campaigns also run one frontend probe per family under
   the campaign's `frontend/` work directory, with a tally of its own.
3. **Read the summary.** Each campaign ends with a tally and one line for
   each cause of failure, most seeds first:

   ```text
   32 programs: FAIL 30, ok 2
      17  COMPILE error DCC-E0902: constant initializer expected near '{'  (seeds 503 504 505 …)
       2  COMPILE ; MIR fN: instruction N uses non-dominating vN  (seeds 502 520)
       1  CRASH dcc stopped without a diagnostic  (seeds 527)
   ```

   A cause is the kind and the diagnostic without its line number. A
   program is reported for the first diagnostic dcc gives, so a common
   cause hides the ones behind it.
4. **Peel a dominant cause off** to see what is behind it, by leaving out
   the constructs that produce it:

   ```sh
   python3 scripts/clang-oracle-fuzz.py --seeds 1-40 --off gclitscalar,clitarr,designated,revindex
   ```

   First note one failing seed of the cause and the options of its run:
   step 5 reduces it with those options, not with the peeling ones.
   `--off` here is for looking further. It does not log or steer the bug,
   and the constructs stay on by default.
5. **Shrink one seed per cause**, with the same `--off` and `--no-swarm` as
   the run that found it, then triage it (next section) before the next
   batch. Do not file from the raw seed; always reduce and confirm.

   ```sh
   python3 scripts/clang-oracle-fuzz.py --reduce 6 --config nopeep --timeout 3
   ```

6. **Widen the batches** once small ones are mostly clean: 300 seeds per
   integer or float generator, with every logged shape steered out.

   ```sh
   python3 scripts/clang-oracle-fuzz.py --seeds 1-300 --configs production --off known --timeout 6 --jobs 6
   python3 scripts/clang-oracle-fuzz.py --gen float --seeds 1-300 --configs production --off known --timeout 6 --jobs 6
   ```

7. **Stop rule:** two consecutive clean batches per generator *after the
   last generator change*. Any edit to a generator re-randomises every
   seed, so the count restarts. Use a fresh seed range for each batch.
8. **Validate confirmed bug changes** before committing: `run-known-bugs.py`
   (expected count of `fails`, zero `FIXED`), `runall.py -mode=full
   -extended` (`SUCCESS`), and
   `python3 -m unittest discover -s scripts/tests -p 'test_*.py'`.

### Results

| Result | Meaning |
| --- | --- |
| `ok` | Same output as the host in every configuration |
| `COMPILE` | dcc rejects the program, or reports a fatal or MIR error |
| `CRASH` | dcc or dccpeep stops without a diagnostic, for example on a signal |
| `VERIFY` | dcc prints a MIR verifier diagnostic and still produces a program |
| `MISMATCH` | The program runs and prints something else; the detail names the first wrong lines |
| `RUN-HANG`, `BUILD-HANG` | The program, or the build, ran past `--timeout` or `--build-timeout` |
| `BUILD` | Another build step failed |
| `limit-only` | Stack overflow, 64K or `out of ram`: a limit of the target, not a defect |
| `INVALID` | The host proof rejected the program; it was not given to dcc |
| `GENERATOR` | The generator raised an exception: a fault in the fuzzer, and the campaign exits nonzero |

`--verbose` prints the reason for each `INVALID`. A few per cent is normal
for the integer and float generators. A rise after a generator change, or
any `INVALID` in a frontend campaign, means the generator made something the
host does not accept or does not agree with; fix the generator.

### Extended constructs

`EXTENDED` in `clang_oracle_gen.py` names the constructs that widen the
search beyond the first generator, each with a feature name for `--off`.
`scripts/README.md` has the full table.

| Features | Constructs |
| --- | --- |
| `bool` | `_Bool` objects, parameters, results, members and casts |
| `vla`, `vla2d`, `vlaswitch` | VLAs with only the first dimension variable, leaving their scope, and a `switch` inside it |
| `clit`, `clitarr`, `gclit`, `gclitscalar` | Compound literals at block and file scope |
| `designated`, `anon` | Designated initialisers and anonymous members |
| `oldstyle`, `callback`, `arrparam` | Old-style definitions, functions as arguments, array-syntax parameters |
| `register`, `const`, `volatile`, `typedef` | Storage classes, qualifiers and typedef names |
| `enumconst`, `macro`, `charlit`, `charhigh`, `string` | Named and character constants, string literals |
| `mixeddecl`, `forever`, `forcomma`, `gotoout` | Late declarations and further loop and `goto` forms |
| `bytes`, `uplus` | Byte access through `(uint8_t *)&x`, unary plus |
| `revindex`, `ptrspell`, `sizeofexpr`, `unbraced`, `elseif` | Other spellings of the same program |
| `blockptr`, `ptrstep` | Arrays, pointers, pointers to pointers and structs declared in nested blocks, and nested blocks that step a pointer with `*++q`, `*q--`, `*(q += k)` or `**qq op= e` |

The float generator has `fbool` and the features above that only change how
a program is written (`SHARED`). The frontend generator's extended families
are `c99-syntax`, `scopes`, `strings`, `headers`, `pragmas`, `anonymous` and
`switch-forms`.

- Each program gets a random subset, about six in ten, from a random stream
  of its own. One rejected construct fails only the programs that have it.
- `--off NAME,NAME` leaves constructs out.
- `--off extended` leaves all of them out. The seeds then name the programs
  of earlier campaigns. Run such a batch as the control when a failure
  might be a generator fault.
- `--no-swarm` puts every construct that is not off in every program. Use it
  to stress combinations once the single constructs pass.
- The generators stay inside what dcc documents. A VLA has one variable
  dimension, the first, and constant inner ones; nothing jumps into its
  scope. A form that `docs/docs/en/01-c-conformance.md` lists as not
  supported must not be generated.

Compiler modes (`--configs modes`) add `debug`, `nonarrow` and
`nonarrow-peep` to the production configurations. Debug code is larger: use
`--tests 4` so its builds stay inside 64K instead of counting as
`limit-only`. A failure in `debug` alone is a defect of `-g` builds.

When campaigns stay clean, widen the generator instead of adding seeds: a
clean run bounds the shapes the generator makes, not the compiler. Compile a
few thousand generated programs with a `DCC_ENABLE_COVERAGE` build of dcc and
compare covered branches before and after a generator change.

Forced MIR candidates (`--configs all`, or a list from `--list-configs`)
force each candidate emitter with `DCC_MIR_SELECT_CANDIDATE`; roughly ten
times the cost, so use 150-seed batches with `--jobs 3`. A failure that
appears only in a forced configuration is latent, not shipped behaviour;
record it as such.

### Long runs and agents

- For long batches, use an asynchronous shell command with a log under
  `build/` and monitor the final tally and exit status.
- Keep every scratch program, reduction and log under `build/`; nothing
  there is committed.
- macOS has no GNU `timeout`; the driver has its own `--timeout` and
  `--build-timeout`. For manual probes use a Perl `alarm` wrapper.

## Triage

1. **Reduce** under one configuration, with a short timeout so hangs reduce
   quickly:

   ```sh
   python3 scripts/clang-oracle-fuzz.py --reduce SEED --config nopeep --off known --timeout 3 --reduce-jobs 3 --work build/clang-oracle-red-SEED
   ```

   Result: `build/clang-oracle-red-SEED/SEED-reduce-nopeep/reduced.c`,
   `.expected` (host) and `.actual` (dcc). Without `--work` it is under
   `build/clang-oracle-fuzz/` (`-float`, `-frontend` for those generators).
   Use `--config peep` when only the peep configuration failed. Preserve
   `--gen`, `--tests`, `--size`, `--depth`, `--off` and `--no-swarm` from
   the original run, along with relevant target options; with other
   settings the seed is another program, and the reducer reports
   `does not fail`. A `CRASH` reduces like a `COMPILE` failure. Use
   `--gen frontend` when reducing a frontend probe, which drops the probes
   that are not needed. The reducer leaves unused typedefs, enumerators and
   macros in `reduced.c`; delete them by hand.
2. **Confirm by hand** with one-statement variants in one file: change one
   thing at a time (constant vs variable, parameter vs global, block vs
   function scope, operand order, the statement before it) and run both
   compilers. Many float and register-placement bugs depend on context, so
   several variants in one file tell you more than one minimal program.
   Direct compile for a fatal diagnostic:
   `./dcc -ffloatio -I . f.c -o f.MAC`; build and run:
   `./dccmake dcc-input=f.c dcc-output=F dcc-floatio=true dcc-peep=false`
   then `cd build && ntvcm -s:0 F.COM | tr -d '\r'`.
   Probes must avoid logged compile-time bugs (for example implicit
   float→int `return`, BUG-046): use explicit casts or assign to a global.
3. **Classify.** Search `compiler-bugs.md` for the same root shape.
   - Same root cause as a logged bug → a bullet in that entry, a comment on
     its issue when authorized, and a steering rule when supported.
   - Fault in the generator or the host proof (program was not defined C,
     or the renderer did not preserve 16-bit semantics) → fix the fuzzer,
     do not file.
   - A construct the conformance page lists as not supported → a generator
     fault; one it lists as supported, or does not mention, that dcc
     rejects → a bug, or a limit to document.
   - Otherwise → new bug.

   To find which extended construct a failure needs, read `reduced.c`, or
   rerun the seed with `--off NAME` for the candidates. Leaving out a
   spelling, qualifier, typedef or constant feature keeps the rest of the
   program; leaving out one that generates statements or objects gives
   another program, so a pass then proves less.
4. **Park host output reproducers** in `tests/known-bugs/bugNNN.c`: failing cases plus passing
   controls, `<stdint.h>` types only, one printed line per shape. Then
   `python3 scripts/run-known-bugs.py --update bugNNN` writes the host
   baseline (it refuses a program ASan or UBSan objects to) and
   `python3 scripts/run-known-bugs.py bugNNN` must say `fails`. For a
   frontend diagnostic that needs a different assertion, preserve the
   original source and headers and use the appropriate compile regression.
5. **Log** a `## BUG-NNN` entry (shape, minimal program, expected vs actual,
   what neighbouring shapes are right, which configurations) and a
   summary-table row `| [BUG-NNN](#bug-nnn) | #issue | kind | defect |`;
   update the open count and the kind tallies below the table.
6. **File when authorized** with `python3 scripts/bug-issue-body.py bugNNN --create` and
   put the issue number in the table row. The tool reads titles and
   cross-references from the summary table, so write the row first. It
   refuses to run if local commits touch `src/` or `DCCRTL.MAC`.
7. **Steer integer or float findings.** Add a feature name to `FEATURES` and `KNOWN_BUGS`
   (`feature → "BUG-NNN"`), a detector in `known_shapes()`, and a rewrite in
   the generator that removes the shape when the feature is off. Edit nodes
   in place. A bug of a whole extended construct needs no detector: put its
   existing feature in `KNOWN_BUGS`. When only one shape of the construct
   fails, split that shape into a feature of its own first (as `charhigh`
   is split from `charlit`), so the rest stays covered. A bug of one compiler mode goes in `MODE_BUGS` under its
   configuration name instead; `--off known` then removes the form only when
   that configuration is tested. Then prove the steer:

   ```sh
   cd scripts && python3 -c "
   from clang_oracle_gen import generate, known_shapes, KNOWN_BUGS, MODE_BUGS
   off = frozenset(KNOWN_BUGS) | frozenset(MODE_BUGS.get('debug', ()))
   assert not any(known_shapes(generate(s, off=off)) for s in range(1, 3001))"
   ```

   (`known_shapes` returns the set of logged features still present; use
   `clang_oracle_float_gen` for the float generator.)

   and re-run the failing seed, which must now pass. Prefer a narrow
   detector: steering out more than the bug costs coverage.

Commit the reproducer, baseline, bug-log entry and generator change
together, with the seed in the message, when committing campaign findings.
Use a fix branch for compiler or runtime changes.

## Closing a logged bug

For bugs tracked with host output baselines, verify the fix as follows.

1. `python3 scripts/run-known-bugs.py bugNNN` reports `FIXED` in peep and
   nopeep, and every other reproducer still reports `fails` (a fix that
   flips an unrelated reproducer must be understood, not just enjoyed).
2. The bug's feature is removed from `KNOWN_BUGS` in the generator and a
   300-seed batch per affected generator with `--off known` is clean. This
   is what proves the facets listed under the entry are covered, not only
   the parked program.
3. `python3 ./scripts/runall.py --mode full --extended` is `SUCCESS`, and
   no existing row of `tests/perf_baselines.csv` changes. Everything in
   `tests/` compiles correctly today, so a fix must not alter their emitted
   code; a changed row in either direction means the fix is wider than the
   defect. Baselines are never moved to accept a regression.
4. The reproducer is promoted to `tests/<name>.c` as a new unit test with
   its baseline and a new `perf_baselines.csv` row, the entry in
   `compiler-bugs.md` is closed, and the authorized issue update links
   the fixing commit. Steps are in `tests/known-bugs/README.md`.
5. The fix keeps the output concise and fast: the narrowest change that
   makes the wrong shape right, ideally emitting what the compiler already
   emits for the neighbouring correct shape listed in the entry, not a
   fallback to a slower or larger schedule.

Group related reproducers by their root cause. Investigate any reproducers
that still fail after the first fix as separate cases.

## Pitfalls

- A seed names a program only together with the generator version and
  `--tests`, `--size`, `--depth`, `--off`, `--no-swarm`. Keep `reduced.c`,
  not the seed.
- New generator constructs get their own feature and draw random numbers
  only when it is on, so earlier seeds still name the same programs with the
  feature off. `scripts/tests/test_clang_oracle_campaign.py` relies on this.
  Add the feature to `EXTENDED` as well, so it takes part in the per-program
  selection and `--off extended` covers it.
- A construct must be valid for both compilers before it is generated: no
  side effects in a compound literal's initialisers (their order is
  unspecified), every VLA element stored before it is read, no `_Bool`
  overlaid by a union or written through a byte pointer, and an argument of
  an old-style function cast to its parameter type, because `int` differs
  in width.
- Operands with no sequence point between them are evaluated in an
  unspecified order. Put an impure call only where the language fixes when it
  runs; otherwise the two compilers may both be right and disagree.
- Expressions refer to declarations, not names. `shadow()` may rename a
  nested-block local to an outer name only when the block neither declares
  nor mentions that name, or a use would bind to the wrong declaration.
- The root toolchain must be built from the checked-out source: compare
  `./dcc --version` with `git describe` before a campaign, and rebuild with
  `python3 scripts/build-dcc.py` when they differ.
- The int generator never spells `int` or `long`; the renderer adds the
  casts and masks that make 16-bit and 32-bit `int` agree. A shape that
  needs a plain `int` must be expressed through `int16_t`.
- Floats are compared as IEEE bits with `-0` folded to `0`; a one-ulp
  difference is a real finding (BUG-039 is the runtime divider).
- `dccpeep`-only failures reduce with `--config peep`; confirm nopeep is
  right before blaming the peephole optimizer.
- Do not test older compiler builds to date a bug; the maintainer treats
  every finding as long-standing.
