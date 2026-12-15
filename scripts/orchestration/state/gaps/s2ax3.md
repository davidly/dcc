# s2ax3 (wrong -g metadata; speculative probes leave declarator globals clobbered)

A nested pointer-to-array declaration leaves `g_ptr_array_*` stale and a later scalar local of the same function
picks it up in the `.DBG` metadata (plain code is unchanged). The narrowing probe (`SpecParseState`) does not restore
`g_ptr_array_*` (nor the typedef/direct function-pointer prototype globals, which later declarators of the same
declaration also read via `copy_funcptr_prototype_snapshot_to_sym`; no output difference found for those).

Minimal repro (probe/S2a/cr/r2.c), `dcc -g`:

    int f(void) { register int n; { int (*pa)[4]; (void)pa; } n = 3; return n; }
    int main(void) { return f(); }

parent and S2a (parity kept):  `;@dcc-var "_f" "n" 33 2 -1 1 0 0 8 0 "4"`   (scalar `n` claims elem_size 8, dims "4")
when `g_ptr_array_*` is restored: `;@dcc-var "_f" "n" 33 2 -1 1 0 0 8 0 ""`

Fix (later batch, with a debug-metadata test): restore `g_ptr_array_dim_count/_dims/_elem_size/_runtime_stride_name`
and the prototype snapshot in `spec_parse_restore`; the output change is limited to -g metadata of such programs.
