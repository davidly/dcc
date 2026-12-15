# T2a: a shift count never widens the shift; fixes BUG-212 (output-changing on a rare class)

Branch `bind/t2a`, head `f97880ec` (one commit on main `d22955a0`). Files: `src/dcc/dcc_mir.c` (+16/-7), `tests/host/mir_verify.c` (+49), `tests/tshlcnt.c` + `tests/baselines/tshlcnt.txt` (new), `tests/perf_baselines.csv` (+1 appended row), `compiler-bugs.md` (+1 regression-table row). Probes/patches: `probe/T2a/`. Matrix details: `reports/T2a-matrix.md`.

**Correction of the earlier claim.** The first version of this batch (and the brief) said the defect was "latent on main, output-neutral". That is true only for non-comma shapes. A code review found, and the matrix below proved, that on main a used compound-shift value is a miscompile (BUG-212) and the fix is NOT byte-neutral on those shapes. The corpus has no such shape (instrumented scan of 1244 tests: 0 triggers), so RG and perf cannot see it.

## Root cause (confirmed, differs slightly from the reviewer's wording)

`mir_resolve_deferred_metadata`, M6 operand widening (`dcc_mir.c` ~13372): for every `MIR_BINARY` whose right operand is wider than `secondary_offset`, `secondary_offset` and (non-compare) `type` take the RIGHT operand's type. Only `deferred_operand_types` shifts were exempt. Nothing in lowering or repair makes a *non-deferred* shift's count harmless there except `mir_lower_shift_count` (~3368), which narrows a long count to `TYPE_INT` when the shifted type is <= 2 bytes, but only if the count's definition is already 4 bytes **at lowering time**.

In the T1 flip the nested-block local count is still an untyped load (type 0) at lowering (`mir_capture_stmt` swaps `n->sym` back to NULL), so no narrowing is emitted; the AST side knows the types so `deferred_types` is 0 and the binary is not marked deferred. Repair later types the count `long`; the shift passes the M6 block and takes the count's type:

| tree | final MIR of p4's shift |
|---|---|
| main, flip=0 (and q1, the function-scope twin) | `binary v6 = v0,v10 type=34 off2=34 op=282` (v10 = int conversion of the count) |
| flip=1, pre-fix | `binary v6 = v0,v1 type=4 off2=4 op=282` -> result propagated into DE (0x7fce0, rc 1) |
| flip=1/2, with the fix | `binary v6 = v0,v1 type=34 off2=34 op=282`; rc 0, 0xfce0 |

So the reviewer's claim is confirmed: the cause is not `ast_ident_symbol` (`T1_OFF=ast_ident_symbol` only changes which path types the shift) but this hybrid-sensitive M6 widening. On main it needs a count that is long but not typed at lowering AND not marked deferred: `mir_compound_rhs_deferred` (~3407-3435) does not look through `AST_COMMA`, so `a <<= (y, y)` with a nested-block long `y` takes this path (do not change that function: looking through the comma, or exempting compound shifts, is also not neutral). Non-comma shapes are narrowed at lowering, hence "latent" only for them.

## The fix and why it is not "exempt every shift"

First attempt (drop the `deferred_operand_types &&` qualifier, exempting all shifts) was **not neutral on main**: my probe `shifts.c` changed in three function-scope forms (`u8 >>= long`, `s8 <<= long`, `s8 >>= long`; `sra h` -> `srl h`, sign-extension code dropped). The reason: on main a byte-typed shift with a narrowed (int) count is widened by M6 to the count's type, which is the only place the byte left operand's promotion to int happens for compound shifts. Exempting shifts regressed that (output still correct, but different bytes). That attempt was discarded.

Final change (`dcc_mir.c`, M6 block): for a non-deferred shift, a count wider than a word (non-pointer, non-float) is treated as the `TYPE_INT` that `mir_lower_shift_count` would have made it. Everything else is untouched (deferred shifts keep their exemption; non-shifts unchanged). It reproduces what lowering would have emitted had the count been typed, so:
- every shape whose count is typed at lowering (all corpus shapes): identical output;
- shapes whose count is typed only later and not deferred (nested-block long reached through a comma, and similar): the shift stays a word shift, the used value is truncated (BUG-212 fixed) and the code is smaller (NOT byte-neutral on those shapes);
- flip: the late-typed long count gives the same type as the function-scope twin (`type=34`/`type=2`, as hoisted).

No new guess/repair logic; no deferral flag involved.

## Other count-driven widening sites audited (none can widen a shift by its count)

| site | verdict |
|---|---|
| `dcc_mir.c` ~3521-3562, 3583 (compound update lowering) | shift branch keeps the target/computation type; `common_arith_type(computation, right)` is in the non-shift `else` only |
| ~5056-5064 (binary lowering) | shift converts only the left to `operand_type`, count via `mir_lower_shift_count` |
| ~11381 (div/mod), 11795 (float), 12193/13898 (deferred arithmetic/compare widening) | op lists exclude shifts (`+ - * & \| ^ / %`, comparisons, floats) |
| ~12583 repair (`left_type` for SHL/SHR), 12607-12640 | already left-type; count conversions "never converted" for shifts |
| ~13340/13357 | comparison / div-mod only |
| ~13372 M6 right-operand widening | **the defect, fixed** |
| ~14191 deferred-shift count narrowing | deferred-only, unaffected |
| `dcc_ast_build.c` 299, 1471 (`ast_promoted_operand_type(n->a)`), `dcc_ast_sizeof.c` 197-210, 398, 452, 542, 597 (`sz_retype_binary` left only), `dcc_ast_support.c` 2067 (promoted left) | left-type only |
| `dcc_mir_homed_cfg.c` 97/142/1476, `dcc_mir_emit_common.c`, `dcc_mir_spilled_cfg.c` | emission by `insn->type`/`secondary_offset` (left), constant counts |
| `dcc_func.c:478`, `dcc_licm.c:342`, `dcc_fold.c`, `dcc_global_scan.c` | classification/const folding, no type derivation |

## Forms tested (`probe/T2a/shifts.c`, 13 left x count combinations x 5 forms, each nested-block vs function-scope twin; plus constant long count, `p[i]` long count, call count, comparison)

Left `u8/s8/u16/s16/u32/s32`; count `s8/s16/u16/s32/u32`; forms `a<<b`, `a>>b`, `a<<=b`, `a>>=b`, `(unsigned char)((a<<b)+1)`; constant `3L`, array element, call result, `<` comparison. (The host compiler is not an oracle because its int is 32-bit; the oracle is the function-scope twin plus the main output.)

The probe's function-scope and non-comma forms are identical on main and the fix. The comma shapes are covered by the matrix (`reports/T2a-matrix.md`).

| compiler | result |
|---|---|
| t2a-base (main) | rc 0, 0 mismatches |
| t2a (fix) | rc 0, 0 mismatches, `.MAC` byte-identical to main for this probe (no comma shapes); output identical to main |
| scratch flip=1, pre-fix | rc 1, 4 mismatches: `u16cl_l_n` (7fce0 vs fce0), `u16cul_l_n`, `s16cul_r_n` (1fffff65 vs ffffff65), `nest_arr` (1ff380 vs f380) |
| scratch flip=0/1/2 with the fix applied | rc 0, 0 mismatches, output identical to main |
| p4 flip=0/1/2 (fix) | rc 0 (was rc 1 at 1/2); q1, q2 rc 0 at all three |

The same-named variants under peep/nopeep: `dccmake` uses peep; RG covers the plain, `-g`, `-gline`, stack and non-narrow modes.

## Gates (final sha `f97880ec`)

- RG: 998 files x 5 modes; the only differences are the 5 modes of the NEW `tests/tshlcnt.c` (expected: it exercises the fix). The other 997 files x 5 modes are byte-identical to t2a-base (plain, `-g`, `-gline`, stack, non-narrow `.mac`/stdout/stderr/rc). Reviewer's instrumented scan: 0 triggers in 1244 tests.
- `gate-auto.py ... full "tshlcnt,tbcshl,tforsco,tforscop,tlong,tlongaud,tlongcnv,tlongexp,tlongopt,tmirfix,tshlmac,tbcsar,tbitfld,ts32"`: PASS (build, unit, diagnostics, known-bugs, diff-check, perf-rows, focus, runall stack/nostack). `build/gate/history.txt`:
  - `ec9edb07 full FAIL clean 2026-12-10T04:40:30+11:00` (superseded commit; focus argument was space-separated, no code failure)
  - `ec9edb07 full PASS clean 2026-12-10T04:41:42+11:00` (superseded commit)
  - `f97880ec full PASS clean 2026-12-10T05:19:18+11:00`
- Perf rows: perf-rows PASS; `git diff d22955a0 -- tests/perf_baselines.csv` is exactly one added line (`"tshlcnt","13842540","14338549","26368","27648"`, appended next to `tshlmac`), no `-` lines.
- Fuzz (fuzzsplit BLK1 BLK2 FLT FRONT, PASS): BLK1 161 ok / 39 limit-only; BLK2 171 / 29; FLT 118 / 2 INVALID; FRONT 34 ok. Equal to the parent.
- deadcode: 103 (= parent).
- MIR host test: `mir-verify-test` failures=0 with the fix; failures=2 (shapes 0 and 1) without it.
- Matrix (`reports/T2a-matrix.md`) was run at the code of `ec9edb07`; `f97880ec` differs from it only in a comment in `dcc_mir.c`.

## Tests

- `tests/tshlcnt.c` (BUG-212, C level): used value and stored lvalue (with neighbours) of `lv <<= (y, y)`, `(y++, --y)`, `((y))`, `(y, (CT)y)` and the function-scope twin, for array element / pointer deref / struct member / pointer-to-struct member, left `int16_t`, `uint16_t`, `uint8_t`, count nested-block `long` / `unsigned long`, `<<=` and `>>=`, 5 inputs x 8 counts (0..15), fixed-width types, no UB, baseline from clang under ASan/UBSan (68 lines). `chk.sh` vs the parent build: DIFF in peep and nopeep (13 hashes wrong: `s16_shl_l_c_{ar,pt,sm,pm}`, `s16_shl_l_i_{ar,pt,sm}`, `s16_shr_u_c_{ar,pt,sm}`, `u16_shl_u_c_{ar,pt,sm}`); vs t2a SAME in peep and nopeep. COM 26112/27264 (chk build), perf row 26368/27648.
- `tests/host/mir_verify.c` `verify_shift_count_never_widens_result` (+ `setup_shift_with_late_long_count`): non-deferred `TOK_SHL`, left unsigned int or char const, right `TYPE_LONG` const; after `mir_resolve_deferred_metadata` the binary's type and `secondary_offset` must stay `unsigned int` / `int`. It pins the width.

## Reviewer points for the design memo (no code changes)

**(a) declarator narrowing before the view is filled: confirmed structurally, not a cause of any of the 310 diffs.** `decl_resolve_declarator` (`dcc_declarator.c` ~424-440) rewrites `type` to `(type & ~15) | TYPE_CHAR | TYPE_UNSIGNED` for narrowed int arrays, register scalars and for-counters (`r->narrow_kind` 1/2/3) before the result is published, so a bound view's `type` is the *storage* type, not the declared C type. In the flip data `audit_symbol` AUDIT_EQ showed view and installed symbol agree on `type`, `size`, `is_narrowed_for_counter` etc. (`T1.view.diff.type` = 0); the guess path reads the live Sym, which carries the same narrowed type, so both paths agree and no flip diff came from it. It is still a design hazard: an AST that is supposed to "track the declared C type" gets the narrowed storage type; the memo should carry the declared type separately (or bind narrowing after the view is complete) before any reader relies on `n->sym->type` as the C type. T1 never measured a diff that depends on it because the narrowing scratch arenas (`norec_narrow_*`) stayed on the guess.

**(b) `hidden_sym` and intercepted lookups: confirmed.** `dcc_ast_build.c` 911-912 sets `n->hidden_sym = n->sym; n->sym = NULL` for a pending block hider, and `ast_ident_symbol` (125-129) does `find_sym(n->sval)` and returns NULL when that equals `hidden_sym`. The flip left `hidden_sym` untouched and only swapped `sym`, so a flipped ident carried a live-table `hidden_sym` next to a bound view, and AST helpers called during MIR lowering (`T1.flip.reader.*`: 49 distinct readers, heaviest `ast_ident_symbol` 37727/63674/66059, `ast_ident_is_const` 27632, `ast_validate_symbols_in` 6865) kept going through the name-keyed interception; `mir_lower_expr` is also called directly for initializers (`dcc_mir.c` ~7610). The bisect (T1) attributed 65 of the 89 flip-diff files to the `hook_sym` site alone and 20 to a single reader (18 of those `ast_ident_symbol`), i.e. the interception layer, not a type disagreement, drove most of the diffs. A coherent flip needs `hidden_sym` retired together with every name-keyed reader of the same ident.

## Bugs found, not fixed

none. BUG-212 (used compound-shift value of a 16-bit memory lvalue by a late-typed long count; repro `gaps/T2ax1.c`, was DIFF on t2a-base peep+nopeep, SAME on t2a) is FIXED by this commit and recorded in `compiler-bugs.md`.

## Notes

- `/home/dave/dcc-wt/t1` (scratch/t1) now has the same `dcc_mir.c` fix applied, uncommitted, and its compiler rebuilt, to confirm p4/q1/q2 and `shifts.c` under T1_FLIP=0/1/2; the committed scratch head `b3c18eaa` is untouched.
- Artifacts: `probe/T2a/{shifts.c,shifts.out,shifts-preflip1.out,p4.c,q1.c,t2a-commit.diff}`.
