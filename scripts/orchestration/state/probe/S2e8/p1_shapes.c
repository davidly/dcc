/* S2e8 Phase 0 probe: shapes of tag-defining spans in blocks and for-inits. */
#include <stdio.h>

int f(int n)
{
    int total = 0;
    int a[2] = { 1, 2 };
    { struct S1 { int x; int y; } s = { 1, 2 }; int k = 3; total += s.x + s.y + k; }
    { int d1 = 5; char buf[sizeof(struct S2 { int p; char q; })]; total += d1 + (int)sizeof(buf); }
    { int d2 = 6; int arr[sizeof(enum E3 { E3A = 3, E3B })]; total += d2 + E3B + (int)sizeof(arr); }
    { struct Out { struct In { int u; } in; int v; } o = { { 4 }, 5 }; int k2 = 6; total += o.in.u + o.v + k2; }
    { struct { int u; int w; } anon = { 7, 8 }, anon2 = { 9, 10 }; int k3 = 11; total += anon.u + anon2.w + k3; }
    { int d4 = 12; struct S4 *lp = 0; struct S4 { int z; } s4 = { 13 }; total += d4 + s4.z + (lp == 0); }
    switch (n) { case 0: { union U5 { int i; char c; } u5; int k5 = 2; u5.i = k5; total += u5.i; break; } default: break; }
    for (struct S6 { int m; } s6 = { 3 }; s6.m < 5; s6.m++) { int k6 = 1; total += k6; }
    for (enum { F7A = 1, F7B } e7 = F7A; e7 <= F7B; e7++) { int k7 = 1; total += k7; }
    { enum { R1 = 1, R2 }; int d8 = R2; total += d8; }
    { enum { R1 = 4, R2 }; int d9 = R1; total += d9 + a[0]; }
    { int d10 = 3; _Static_assert(sizeof(int) == 2, "int"); int d11 = d10 + 1; total += d11; }
    { typedef int T12; T12 d12 = 4; int d13 = d12 + 1; total += d13; }
    return total;
}

int main(void)
{
    printf("%d\n", f(0));
    return 0;
}
