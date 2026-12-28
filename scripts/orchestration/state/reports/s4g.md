# S4g: stores and addresses typed when lowered (2026-12-28)

Commits: 13 on main from 51799b8d, last bf1cf721. Proof: `s4g-proof.md`; reviews: `s4g-cr.md` (BLOCKING), `s4g-cr2.md` (BLOCKING), `s4g-cr3.md` (NON-BLOCKING ONLY).
The census ran at 2e2bc463; only two dccpeep passes changed after it, so its counts hold for bf1cf721.

| Part | Result |
|---|---|
| S4fx02-06 | Fixed, one test each: tmembnam, tbug194, tanonblk, tprmtyp, tdeclvis (each fails on the parent) |
| Typing | Stores, addresses, arrays and structs take their declared type when MIR is made |
| Matchers | Not rewritten: 125 digest-gated kernel views keep the hand-tuned forms |
| Backend | (ix+d) access for members, bit-fields and high bytes; stored words stay in HL; return-type notes for dccpeep |
| Also fixed | comma pointers (tcommapt), struct call to a nested struct (tstrcall), `(k ? p->v : la)[i]` (tcondarr), a local function pointer hiding an inline function (tfphide, was wrong code), prototype table over-read |
| dccpeep, old bugs | stores deleted that a pointer or volatile read could see (tframeal), `inc hl` dropping a live D, merged volatile reads |
| Rows re-recorded | tfconv 56194 -> 56290 cycles, 5760 -> 5888 bytes; tvolopt 80874 -> 80912; tpowwide 1257189 -> 1264523 (peep). The old numbers came from deleted stores; approved by the user |

## Census (4261 compiles, S4f -> S4g)

| | S4f | S4g |
|---|---:|---:|
| all repair events | 1329891 | 801911 (-40%) |
| M2.retype_untyped | 312083 | 1453 (-99.5%) |
| M2.retype_address | 189438 | 33 (-99.98%) |
| A5.ident_type_int | 31636 | 15192 (-52%) |
| A2.base_unresolved | 86562 | 83653 (-3%) |
| repair-free compiles | 297 (7.0%) | 1011 (23.7%) |

## What still fires
- M2.retype_untyped and M2.retype_address: declarations of nested blocks that are not bound with a type: function pointers without a typedef, row pointers (`int (*r)[3]`), block-scope `extern`, arrays of volatile, and a name reused at two widths. No repair was deleted: these still reach both.
- The largest left are the block probes (P2), hidden names (A1), alias notes (M1) and multidimensional bases (A2, M5).

## Open
- BUG-272 (block function declaration under a local), BUG-273 (row in a comma expression), BUG-274 (more than 16 parameters), BUG-275 (nested function pointer without a typedef: wrong result with `float`), BUG-276 (inline function calling its function-pointer parameter). All are on the parent too.
- dccpeep drops a volatile read right after a store of the same value. Fixing it costs tcharbit 28 cycles and 128 bytes and tstarand 15 cycles; needs the user's decision.
- dcc compile time grows faster than quadratic on one function with 100+ address-taken arrays (parent too: 1.2 s at 100, 5 s at 150).
- dcc runs one more selection round on some functions (indexcse, cursor probes: 1.4-1.5x, constant) and picks better code.

## Lessons
- /tmp and /dev/shm are RAM disks here: failed runall trees and local ASan builds ran the machine out of memory.
- `GATE_BASE` must be set for prove.py as well when a row was re-recorded.
