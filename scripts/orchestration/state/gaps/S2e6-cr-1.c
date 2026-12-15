/* S2e6-cr-1 (accepted class, NOT blocking): invalid same-scope redeclaration that dcc silently accepts.
 * `static struct S a;` followed by a same-scope redeclaration (struct S a;) and then a nested
 * block `struct S a`: parent's M1 resolves the nested `a` to the static (_Z0002, wrong);
 * current binds the nested block's own slot (ix-N).  Only .MAC differs (rc/stdout/stderr identical).
 * 144 instances out of 1568 generated (inv2 matrix): first declaration `static int a;` or
 * `static struct S a;`, second any of {int, static int-less kinds: struct S, union U, int *, int[3],
 * volatile int, float, volatile struct S, extern int/struct S, const int, struct S *}, inner block or
 * for-body `struct S a` / `union U a` / `volatile struct S a` / `int a`.
 * Reversed order (`struct S a; static struct S a;`) and static+static do not differ.
 * Diff: parent  ld (_Z0002),hl ...   current  push ix / ld de,-10 / add hl,de ... */
struct S { int x; int y; };
int F(void)
{
  int r = 0;
  static struct S a;
  struct S a;
  { struct S a; a.x = 1; r += a.x; }
  r += a.x;
  return r;
}
