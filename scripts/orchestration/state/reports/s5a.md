# S5a: declarations are bound once

Parent: e99b5e1b (S4h). Final code commit: e5c3f233. Pushed as e7726e5d. CI run 52330555460: Ubuntu and Windows pass. **macOS was not tested**: GitHub had no runner for the job in the first run or in three reruns of that job.

The support check no longer replays the declarations of `for` statements and compound statements. Every block declaration is
resolved once, when the tree is built, and later stages find a name by its declaration record.

## Census, before and after
4261 compiles that build on all trees (`reports/ast-coverage-s5a/`). "Before" is S4h's census.

| | Start (B0) | S4h (before) | S5a (after) |
|---|---:|---:|---:|
| repair events | 3460453 | 542280 | 217795 |
| repair-free compiles | 273 (6.4%) | 1706 (40.0%) | 1709 (40.1%) |
| family P (probes) | 401048 | 320035 | 0 |
| family M (MIR) | 779964 | 121456 | 118299 |
| family A (names and types) | 2137159 | 52950 | 51807 |
| family D (deferred) | 142015 | 47707 | 47557 |

Per counter, over every compile that built in both censuses (a slightly larger set):

| Counter | S4h | S5a |
|---|---:|---:|
| P1 for_probe + for_probe_mir | 17271 | 0 |
| P2 block_probe + block_probe_mir | 228528 | 0 |
| P3 (three counters) | 77718 | 0 |
| M11.probe_home | 3052 | 0 |
| A1.hidden_sym | 29024 | 28856 |
| A1.mir_ident_symbol_hidden | 18216 | 18216 |
| A1.ident_hidden | 3714 | 3392 |
| M1.alias_noted | 82077 | 82077 |
| M1 rewrites of a struct name | 201 | 60 |

**A1 and M1 are not clearly down.** The support check no longer causes them, but the MIR builder still looks names up by spelling and
notes an alias for every renamed block object. That is step S5c of the plan. It is also why the number of repair-free compiles did not move:
M1.alias_noted alone fires in 2008 of the 4261 compiles.

## Repairs
| Repair | Result | Argument |
|---|---|---|
| P1 (for probe) | deleted | Its only caller was the support check of `for`, which now asks the bound records |
| P2 (block probe) | deleted | The same for compound statements |
| P3 (neutralize a probe's MIR) | deleted | `mir_neutralize_probe_since` and `mir_neutralize_decl_probe_since` have no caller once P1 and P2 are gone. The scans for a probe's store or VLA allocation looked for memory flag 128, which only function-body declarations set; no block name or object is shared with those (2543 set, none for a block name, no match) |
| M11 (shared home) | **kept** | It does not depend on probes. A block variable that takes over a closed sibling's object can meet an enclosing variable of the same name: tests/tblkhome.c reaches it, so it cannot be deleted. Its probe counter is 0 because the probes are gone; the sharing itself remains |

GL6 is closed by the bound records; its tests are tbug195, tbug206 and tbug208.

## Functions that lost their form
101 function and site pairs in 73 programs stopped matching an exact kernel when their types were settled earlier. All have a kernel
view. There are 125 records: 106 for the usual builds and 19 for functions whose kernel also has to match under -fhexio, -foctio, both, or
neither. No kernel is lost in any of eight option sets (plain; stack check with float and long printf; -c; -gline; -fhexio; -foctio; both; neither).

attnc11: check_sequence, count_predictions, softmax; bint: next, run (spilled), split_lines; catalan: div_small (spilled), main; cint: preprocess; cobint: tokenize_stmt; cpmenumd: file_size; fint: next, run_at (spilled); forint: bump_sym_val; ln2: add (spilled), main, mul_div (spilled); mir-clobber/direnum3: enumerate; mir-clobber/direnum9: enumerate; nqueens: main, solve; pihex: fun; ptrig: main; tarray: ShowBinaryData, main, test_many; tbdos: main; tbfinit: main; tbios: main; tc89c2: test_strtod; tc89fini: main; tc89flta: main; tc89qual: main; tc99apar: main; tchess: search; tclit: check_value_literals, check_value_literals_extra; tcpirlp: chk; tfopenw: main; tforblk: main; tforfrm: palindrome; tforinc: deref_compound_init; tforsco: main; tfpcall: main; tfpos: main; tfpraw: main; tfreopen: main; tgnarly: main; thoistbc: sliding_max; tidxasgn: main; tlmod: main; tlmul: main; tlngnarw: heap_pop, heap_push; tlog: logf; tm: main; tm1mu: main; tmathf: main; tmodp2: main; tnestfor: main; too: cells_checksum, cells_fill, test_multidim, test_size_inference2; tpeepal: byte_loop_alias; tpeepi: count_open (spilled), highest_open; tphi: main; tpihexb: main, parse_block_arg, visit_indices (spilled); tprintf: main; tpromo2: main; tpromo32: main; tptrarr: step; tptrinit: list_reverse; tptrlhs: touch_locals; trig: main; trowptr: memory_target; tsjdeep: main; tsparse: main; tsretmem: main; tstr: test_wide; tstrconv: main; tstring: main; tsvbuf2: main; ttrig: asinf, main; tunion2: main; tvapinit: join; tvla: vla_in_loop (spilled), vla_ptr10d_deref_chain, vla_ptr2d_deref_chain, vla_ptr2d_deref_chain_switch, vla_ptr2d_deref_chain_while, vla_ptr3d_deref_chain, vla_ptr3d_deref_chain_do; tvlaparm: smooth; tvlax: goto_stable (spilled), loop_stable (spilled), nested_stable (spilled)

## Speed and size against the parent
All test programs, cycles and bytes, with and without dccpeep:

| | peep cycles | nopeep cycles | peep bytes | nopeep bytes |
|---|---|---|---|---|
| parent | 90705753782 | 99197157559 | 4664576 | 4889472 |
| S5a | 90598905716 | 99142387279 | 4656512 | 4878464 |

No recorded row is exceeded and none was changed; 14 were appended. 13 programs are worse than the built parent in at least one of
the four columns (peep cycles / nopeep cycles / peep bytes / nopeep bytes). Each is at most 0.5% of the cycles or one 128-byte step:

| Program | Parent | S5a | Row |
|---|---|---|---|
| tblkhide | 205055 / 205927 / 6272 / 6400 | 205158 / 205726 / 6272 / 6272 | 205219 / 206087 / 6272 / 6400 |
| tblkpar | 184990 / 189582 / 4480 / 4736 | 185298 / 188609 / 4480 / 4608 | 185466 / 190091 / 4608 / 4864 |
| tbytepre | 65498 / 78632 / 7168 / 12288 | 64744 / 79020 / 7168 / 12416 | 71168 / 85028 / 7936 / 13184 |
| tcmpval | 39201 / 41122 / 6784 / 7168 | 39201 / 41128 / 6784 / 7168 | 39202 / 41326 / 6784 / 7168 |
| tcommbk | 116856 / 122695 / 5632 / 6272 | 116867 / 121889 / 5632 / 6144 | 124014 / 132161 / 6784 / 7680 |
| tenumshd | 235718 / 244566 / 8704 / 9472 | 234778 / 244920 / 8704 / 9344 | 239343 / 247860 / 8832 / 9728 |
| tfldcnv | 3652779 / 3722863 / 28416 / 29824 | 3655719 / 3714773 / 28544 / 29696 | 3718731 / 3790347 / 28672 / 29952 |
| tlocansz | 34042 / 34463 / 3456 / 3584 | 33942 / 34477 / 3456 / 3584 | 34217 / 34666 / 3584 / 3584 |
| tmirload | 25557 / 26718 / 4224 / 4352 | 25614 / 26644 / 4224 / 4352 | 25728 / 26902 / 4224 / 4352 |
| tppasg2 | 130614 / 134862 / 7040 / 7296 | 130124 / 134506 / 7040 / 7424 | 132073 / 136826 / 7168 / 7552 |
| tregdecl | 89774 / 92436 / 3968 / 4224 | 89774 / 92876 / 3968 / 4224 | 90741 / 93308 / 4096 / 4352 |
| tszblock | 42891 / 43357 / 3328 / 3328 | 42941 / 43209 / 3328 / 3328 | 43045 / 43435 / 3328 / 3328 |
| tszswap | 40310992 / 58955737 / 3840 / 4096 | 40311014 / 57333330 / 3840 / 4096 | 41257074 / 62440277 / 3840 / 4224 |

They come from a different but equally ranked form, or from the same form in which dccpeep finds less to fold.

**The choice between candidates (asked by Dave).** The cost estimate read the text before dccpeep. tarrtd therefore chose a form
that was 1287 cycles and 256 bytes worse than the parent's. The estimate now ignores stores that dccpeep deletes, but only
when two candidates tie. Using it for every comparison, or for scores within 1% or 3%, made 73, 31 and 66 programs worse. Folding reloads, byte
compares and unreachable code as well changed nothing useful at ties, or made tmirfuse worse than its row, so those were left out.
tarrtd is back to 25226 cycles and 3968 bytes.

## Frame layout and .DBG
874 programs built with -g on both trees: no line record and no variable offset differs. Nine variables have another struct
number, because a struct is registered once instead of once per pass. The `;@dcc.frame-objects` note of 15 programs lost
duplicate entries only. This comparison ran at 240657ad and was not repeated on the final commit.

## Bugs fixed
- **Reported by Dave:** `u8 < sizeof(arr) - 1` was compared as a 16-bit signed value since cba31f73. It is a byte compare again (tbytcmp).
- BUG-195, BUG-206, BUG-208, BUG-272, BUG-278, BUG-279.
- `va_arg` of a loop body ran at the start of the function (tvaloop).
- A struct in the array bound of a member overwrote that member (ttagbind).
- `(k ? 0 : p)[1][2]` and `(*p++)[1].c` (trowcond); `(k ? p : v) + 1` with a `void *` arm stepped by a row (tvoidrow).
- Undeclared names in dead declarations are errors again (diagnostics test undeclared-in-dead-declaration).
- dccpeep could move an argument by removing an unused save of IY when the frame's address was taken. dcc does not emit that pair today.

## Bugs found, recorded and open
- BUG-280: a global row pointer initialized in braces, through a cast or with a member's row steps by elements.
- BUG-281: a block's `extern` function that hides an object of an outer block works only in a direct call, `f(x)` or `(f)(x)` (tblkfn). Other
  uses are rejected, also when it hides a pointer or is a printf-family function. An always-true test such as `if (f)` is therefore
  rejected now, and a later initializer still reads the hidden object.
- BUG-282: `int typedef T;` is rejected.
- BUG-283: a struct defined in `sizeof` in an initializer cannot be used by the next declaration.
- BUG-284: `(int16_t (*)[5])v - p` counts elements instead of rows.
- **BUG-285, the most serious:** some exact kernels ignore `%x` and `%o`, so a small program such as `printf("%s %o\n", msg, f(9))` can print a literal `o`. Older than this batch. I left it out because a guard must discard a kernel's text and external names after it was accepted.
- Calls of undeclared functions, missing labels and redeclarations after a `return` are still accepted, as in the parent.
- `(k ? p : Z0)[1][1]` and similar forms are still rejected.
- `tcapblk` built with -gline writes 14 million lines of assembler and takes over 100 s, on both trees. Old and quadratic.
- tests/na.c reads past the end of its `help` string and prints the bytes that follow it. Its screen differs from the parent's by one byte for that reason. It is a fault in the test program; I did not change it.
- Some row expressions of variable-length arrays are still rejected or untyped (shape 44).

## Checks
All on e5c3f233 unless a line says otherwise. It only deletes two uncalled functions from 81a56e92; both object files are byte-identical.

- Proof 7 of 7: gate, rg and rg-e1 (1957 differences each, the same set), fuzz on local, mint and bee (no wrong result), performance (0 rows
  changed, 14 appended), verify.
- Of the 1957 differences, 1892 are assembler text. The 65 changes of errors or exit codes are all in new tests that the parent rejects.
- Each differing test was also built and run with -g, -gline and without narrowing: 1186 runs give the same output, 41 do not build on the parent
  and match their baseline, and only na.c differs (see above).
- Under those options a few programs are slower than the parent: with -gline tpromo32 1.31%, ln2 0.42%, tmirload 0.24%, tblkpar 0.17%; with -g tlocansz 0.36%.
  With both hex and octal options changed, tforblk is 241 cycles slower, and tsparse is slightly slower with -foctio -fno-hexio.
- Sanitizers: no finding.
- Compile time: all tests together 24.15 s, parent 24.17 s. tests/tcapblk.c had gone from 0.43 s to 0.93 s because two big functions now fit the regional
  plan; 81a56e92 brings it to 0.50 s. A function with 100 locals went from 0.16 s to 0.03 s. A `locals` probe was added to the scaling script.

- Adversarial review 1 (240657ad): BLOCKING, five findings: a tag in a block `_Static_assert` and more than eight tag bodies in one
  declaration were rejected, a `void *` arm and a hidden function pointer gave wrong code, and views did not fire under -gline and the
  hex and octal options. Checking them turned up a sixth: undeclared names in dead declarations were accepted.
- Adversarial review 2 (e33e28b3): BLOCKING on two of the fixes. The view digest no longer told `%d` from `%x`, and a block's `extern`
  printf that hides an outer object lost its conversions. Both items had now blocked twice, so both were taken out: the digest counts the
  flags again with exact records instead, and the hidden outer object is rejected as before. That fix is on the local branch s5a-block-extern.
- Adversarial reviews 3 to 5: BLOCKING, all on which uses of such a hiding function to reject. The rule was narrowed until only calls are accepted.
- Adversarial reviews 6 (6d5e2e80) and 7 (81a56e92, whole range): NON-BLOCKING ONLY. Notes: a shadowed `uses` name in
  mir_begin_regional_home_plan, and an `if (f)` test of a hiding function that is rejected.
- Adversarial review 8 (e5c3f233, that commit): CLEAN.
- Compile scaling, same host: growth like the parent's. The `blocks` probe at 1000 looked slower in one run (0.234 s, parent 0.182 s); nine interleaved runs give 0.179 s of CPU, parent 0.220 s. 4000 nested blocks take 0.54 s of CPU instead of 0.86 s.
- The fuzz ranges in prove-parent-tallies.json were raised because more programs fit in memory (BLK1 172 -> 180 ok, BLK2 183 -> 188).
- bee lost its network for about an hour during the first proof run and came back after Dave rebooted it. Its log shows normal running until then. It
  is on Wi-Fi; a network cable would help.

## Taken out of the batch
A block's `extern` function that hides an object of an outer block (branch s5a-block-extern, commit e33e28b3): works for ordinary functions, wrong
for the printf family. It needs the printf check to use the function's symbol instead of its spelling.

## QUESTIONS FOR DAVE
1. ln2, tpromo2 and tpromo32 are 0.05% to 1.3% slower than the parent, and tpromo2, tpromo32 and tfpos 128 bytes larger, in some option sets that no row measures (for example -gline). The
   parent had lost their kernel there by accident; now the same kernel runs as in the default build. ln2 also gets 640 bytes
   smaller. I left this. Do you want rows for such option sets?
2. BUG-285 can print wrong text in small programs. I recommend it as the first item of the next batch, before more coverage work. Do you agree?

## Recommended next
1. BUG-285.
2. S5c: name lookups in dcc_mir.c by bound symbol. It covers M1.alias_noted (81158 events in 2008 compiles) and A1 (about 47000 events), and is
   the main thing that keeps compiles from being repair-free.
3. The deferred sizes D.sizeof and M3.deferred_sizeof (44874 and 11027 events in 1627 compiles).
