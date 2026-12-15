# fgline (BUG-112) — DONE, head efa9b4c6 (rebased on 4bcbc695), full PASS clean (bee)

Cause: output of -gline is quadratic by design (every debug event re-emits ;@dcc-loc for every declaration; N=500 blocks = 100 MB .mac),
so scaling can't become linear without changing output (forbidden). The super-quadratic part was mir_find_object() (linear scans of
declarations + block bindings for "#b" names) per record = cubic, plus byte-at-a-time stream copy/hash/gets/printf.
Fix: mir_debug_decl() caches per-declaration object + name prefix (freed in mir_release_debug_object_states; frame offset not cached,
spilled candidates adjust it); mir_try_selector uses mir_stream_copy; mir_stream_gets memchr; mir_stream_content_hash (shared with
copy_to_file); deferred-body copy fread/fwrite (dcc_func.c emit_needed_deferred_bodies).
Dead code: static mir_stream_hash (dcc_mir_select.c). deadcode.sh: 103.
Timings (user s, loaded host, old->new): blk N=250 1.9->0.5, N=500 8.7->2.05, N=1000 72->8.7; szf N=500 18->4.1, N=1000 96->17; for N=500 ->3.4;
many locals one block N=800 23.9->6.5; tcapblk -gline 64->~12.6; plain/-g unchanged. Remaining growth is O(output) ~ N^2 (RAM ~4 GB for szf N=1000).
fn/statics/globals/labels shapes: no issue.
Tests: none added (tcapblk is the test); no perf rows. compiler-bugs.md: BUG-112 Found row.
Gates: RG 982 files x 5 modes identical vs 4bcbc695; full PASS clean efa9b4c6; fuzz BLK1 200 (ok 161, limit-only 39) + FRONT 34 ok (pre-rebase sha).
Bugs found, not fixed: none. Orchestrator: hosts.rgcost.json straggler entry for tcapblk can be reduced.
