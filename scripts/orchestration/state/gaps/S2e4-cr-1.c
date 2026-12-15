/* S2e4 code review, blocking item 1 (invalid program: same-scope redeclaration
 * of a function-scope static, accepted silently by dcc on parent and current).
 * A nested-block array/VLA that hides the pair is now stamped #d and resolves to
 * its own slot; on the parent the M1 name rewrite resolves it to the static
 * (_Z0002), so .MAC differs (rc 0 both, no diagnostics either side).
 * dcc -I. f.c -o f.mac ; any mode, env unset and DCC_BIND_AUDIT=1.
 * f5: parent  ld hl,(_Z0002) / ... ld (hl),e ... (indexes through the static int)
 *     current push ix / ld de,-7 / ... ld (hl),3 / ld l,(ix-6) (the block's array)
 * Valid-C variants (no same-scope redeclaration) are byte-identical. */
int f5(int n) {
    int r = 0;
    static int a;
    int a;
    { int a[3]; a[1] = 3; r += a[1]; }
    return r;
}
int f3(int n) {
    int r = 0;
    static int a[3];
    int a;
    { int a[n]; a[1] = 3; r += a[1]; }
    return r;
}
