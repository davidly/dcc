/* Same-named variables of nested and sibling blocks share homes only when their
 * lifetimes are apart. */
#include <stdio.h>
int g;
void use(int *p) { g += *p; }
int f(int n)
{
    int r = 0;
    { int x = n; r += x; }
    { int x; int y = 5; { int x = 3; r += x * y; } x = 7; r += x + y; }
    { int x; { int x; x = n + 1; r += x; } x = n; { int x = 9; r += x; } r += x; }
    { int x = 1; { int x = 2; { int x = 3; r += x; } r += x; } r += x; }
    for (int x = 0; x < 2; ++x) { int x = 4; r += x; }
    for (int x = 0; x < 2; ++x) { for (int x = 0; x < 3; ++x) r += x; r += x; }
    { int a[3]; int x; a[0] = 1; a[2] = 2; x = 4; r += a[0] + a[2] + x; }
    { int b[3]; int x = 6; int y; b[1] = 3; { int x = 8; y = x; use(&x); } r += b[1] + x + y; }
    switch (n) { case 5: { int x = 2; r += x; { int x = 1; r += x; } break; } default: { int x = 11; r += x; } }
    return r;
}

static int vlas(int n)
{
    int r = 0;
    { int v[n]; v[0] = 3; v[n - 1] = 4; r += v[0] + v[n - 1]; }
    { int k = 2; int v[n + k]; v[0] = 5; v[n] = 6; r += v[0] + v[n] + k; }
    { char v[n]; v[1] = 7; r += v[1]; }
    { int q; { int v[n]; v[2] = 9; q = v[2]; } { int v[n]; v[2] = q; r += v[2]; } }
    return r;
}

int main(void)
{
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    int first = f(2);
    int second = f(5);
    printf("%d %d %d\n", first, second, g);
#else
    printf("%d %d %d\n", f(2), f(5), g);
#endif
    printf("%d %d\n", vlas(3), vlas(6));
    return 0;
}
