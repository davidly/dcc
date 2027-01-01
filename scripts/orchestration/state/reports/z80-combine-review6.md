VERDICT: NON-BLOCKING ONLY

Branch z80-combine 25e1f9e7 against parent 7a5ce45a. I found no program that the
branch gets wrong, rejects or slows down and the parent does not. The three notes
below are present on both trees. Files are in ~/dcc-wt/rev2bs/v6/m.

## Notes

### N1. dccpeep deletes a live constant before a constant test (both trees, wrong value)

Reproducers: rd301.c, rd183.c. With peep both trees print 65224 and 200 where clang
prints 1 and 1. With nopeep both trees are right.

Minimal assembly, h2.mac:

    ld hl,1 / ld a,h / or l / jp nz,L1 / ld hl,250 / L1: ld de,0 / push de / push hl / call _g

dccpeep's output has no load of HL before `push hl`.

Cause: src/dccpeep/peep_pass_once.c, the constant test fold (about 984-1030), calls
`regs_read_after(i + 3, PEEP_REG_HL, 0)` at line 1007. The scan starts after the jump,
so it follows only the fall-through, where HL is overwritten, and misses the read at
the jump target. Suggested, not tested: start at `i + 2`. The calls of the same form at
167, 849, 937 and 1076 deserve a look; I have not shown any of them to be wrong.
I found no entry for this in compiler-bugs.md.

### N2. dccpeep joins reads of a volatile global word (both trees)

Reproducer: vr.c, `volatile int w; n = f5(w, w, k, w, w, 2);`. The .mac of each tree has
four `ld hl,(_w)`, the peep output one, and g1 is identical in both:

    ld hl,(_w)
    ld c,l              ; peep: global_word_cache_store
    ld b,h
    push hl
    push bc             ; peep: global_word_cache_load_push_cached_bc
    ld hl,(_k)
    push hl
    push bc
    push bc

Cause: the global word cache (src/dccpeep/dccpeep.c, about 6851) does not ask
`peep_symbol_is_volatile`. Not blocking, because the parent loses the same reads. It is
not the recorded open entry, which is about volatile frame objects. In the random
traces 14 of 468 programs had fewer volatile reads with peep than without; the same
reads were missing on the parent each time. I reduced only this form.

### N3. Wrong code with a diagnostic selector only (both trees)

v6/p5/s00165.c with `DCC_MIR_NO_EXACT=1 DCC_MIR_PREFER_REGIONAL=1` is wrong, also with
nopeep, so it is dcc's. The default build is right. Not reduced.

## What was checked

(A) Read 6358b289 and ea8ef887 in full. No fault found.

Volatile access traces (order and count of accesses, parent peep / branch peep /
branch nopeep):

| Seeds | Programs | Traced | Lost or reordered against the parent | Accesses |
|---|---|---|---|---|
| 9000-9039 | 80 | 75 | 0 | 36716 |
| 20000-20249 | 500 | 468 | 0 | 227462 |

The 32 programs of the second run that were not traced are rejected by both trees.
test_volatile_globals.py: 3 tests OK.

(B) and (C) Random programs, each built by both trees and its output compared with clang:

| Programs | Count | Same on both | Rest, alike on both trees |
|---|---|---|---|
| Struct pointers in frames, aliases, unions, recursion, long/float halves (peep) | 4460 | 4424 | 36 clang side failed |
| Same local name, other types per block (peep) | 2000 | 2000 | |
| `p[][n]` with n changed, inlined results to char/_Bool/long (peep) | 2200 | 2198 | 2 wrong (N1) |
| Spilled-all selector | 500 | 497 | 3 clang side failed |
| Homed selector | 500 | 500 | |
| Regional selector | 500 | 493 | 6 clang side failed, 1 wrong (N3) |
| dcc-debug=lines | 500 | 494 | 6 clang side failed |
| dcc-no-narrow=true | 500 | 497 | 3 clang side failed |
| nopeep | 500 | 494 | 6 clang side failed |

The selector, debug, narrow and nopeep rows reuse programs of the first two rows or of
sets p4 to p6.

- trowlen, trowin, tvlastep, tinlres, tinlconv, tinlvrow, tinlcap4: SAME, peep and nopeep (branch).
- clang-oracle-fuzz 771000-771160: 142 ok, 19 limit-only. With `--gen float`
  772000-772060: 60 ok, 1 INVALID (not looked at).
- typed-expr-fuzz prog, scope, store 773000-773100: 101 of 101 each.

dccpeep seconds, parent / branch:

| Probe | 100 | 200 | 400 | 800 |
|---|---|---|---|---|
| one | 0.23/0.24 | 0.76/0.78 | 2.77/2.81 | rejected by both |
| many | 0.22/0.24 | 0.65/0.67 | 2.12/2.13 | 7.51/7.63 |
| steps | 1.52/1.53 | 5.91/5.91 | rejected by both | rejected by both |

The growth near 4x per doubling is already on the parent. The machine was loaded, so
small differences mean nothing.

Not run: the full test suite, prepush.py, check-compile-scaling.py, sanitizer builds.

## Missed Z80 sequences (id.c, seen in the branch's output, not measured)

- `dec hl / ld de,6 / add hl,de`: use `ld de,5 / add hl,de`.
- A sum stored in a frame slot and reloaded into BC: `ld c,l / ld b,h` after the `add`.
- A pointer kept in a slot while another long is read: `push hl` / `pop hl`.
- `inc hl` twice after every reload of the same pointer: keep the stepped pointer.
- `&s` and a copy of a parameter kept in extra slots: use the parameter's own slot.
- Long plus 5 by byte steps through A: `ld bc,5 / add hl,bc`, then carry into DE.
