/* S2e8 Phase 0 probe: typedef, _Static_assert, tag-only and failed-bind spans in blocks and for-inits. */
#include <stdio.h>

int f(int n)
{
    int r = 0;
    { int a = 1; typedef int T1; T1 b = 2; r += a + b; }
    { int a = 3; _Static_assert(1, "ok"); int b = 4; r += a + b; }
    { int a = 5; struct Only { int x; }; struct Only o = { 6 }; r += a + o.x; }
    { int a = 7; enum { E1 = 8 }; r += a + E1; }
    for (int i = 0; i < n; ++i) { typedef long T2; T2 t = i; r += (int)t; }
    return r;
}

int main(void)
{
    printf("%d\n", f(2));
    return 0;
}
