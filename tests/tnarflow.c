/* BUG-375: an int is kept in a byte only if every write to it is proved to fit:
 * also those in a do, a switch, after a label, inside an expression and in a
 * loop that changes what was known before it. */
#include <stdint.h>
#include <stdio.h>
static int id(int n) { return n; }
static int f0(int n)
{
    register int r;
    do { r = 300; } while (0);
    return r + 0 * n;
}
static int f1(int n)
{
    register int r;
    switch (n) { case 1: r = 300; break; default: r = 5; }
    return r + 0 * n;
}
static int f2(int n)
{
    register int r;
    r = 1; if (n) goto x; n = 2; x: r = 300;
    return r + 0 * n;
}
static int f3(int n)
{
    register int r;
    r = 1, r = 301;
    return r + 0 * n;
}
static int f4(int n)
{
    register int r;
    if ((r = 300) > n) n++;
    return r + 0 * n;
}
static int f5(int n)
{
    register int r;
    r = 0; for (n = 0; n < 2; r = 300, n++) ;
    return r + 0 * n;
}
static int f6(int n)
{
    register int r;
    r = 0; n ? (r = 300) : 0;
    return r + 0 * n;
}
static int f7(int n)
{
    register int r;
    r = 0; if (n && (r = 300)) n++;
    return r + 0 * n;
}
static int f8(int n)
{
    register int r;
    id(r = 300);
    return r + 0 * n;
}
static int f9(int n)
{
    register int r;
    int m; m = 1000; r = 0; while (m > 9) { r = m - 5; m = 3; }
    return r + 0 * n;
}
static int f10(int n)
{
    register int r;
    int x; x = 5; r = x * x * x * x;
    return r + 0 * n;
}
static int f11(int n)
{
    register int r;
    int x, y; x = 5000; y = 9; r = x / y;
    return r + 0 * n;
}
static int f12(int n)
{
    register int r;
    int x; x = 700; r = 0 + x;
    return r + 0 * n;
}
static int f13(int n)
{
    register int r;
    r = 5; while (r--) ;
    return r + 0 * n;
}
static int f14(int n)
{
    register int r;
    int k; k = 5; r = 0; for (n = 0; n < 2; n = n + 1) { r = k - 1; k = 0; }
    return r + 0 * n;
}
static int f15(int n)
{
    register int r;
    int k; k = 0; if (n > 7) k = 5; r = k - 1;
    return r + 0 * n;
}
static int f16(int n)
{
    register int r;
    for (r = 0; r < 200; r++) if (r == 150) r = 255;
    return r + 0 * n;
}
static int f17(int n)
{
    register int r;
    signed char c; c = -56; r = c;
    return r + 0 * n;
}
static int f18(int n)
{
    register int r;
    int8_t c; r = c = 100; r = r + r + r;
    return r + 0 * n;
}
static int f19(int n)
{
    register int r;
    { extern int late; r = late; }
    return r + 0 * n;
}
static int f20(int n)
{
    register int r;
    extern int late; r = late;
    return r + 0 * n;
}
static int f21(int n)
{
    register int r;
    int a[3]; a[1] = 300, a[0] = 1; r = a[1];
    return r + 0 * n;
}
static int f22(int n)
{
    register int r;
    int a[3]; do a[1] = -1; while (0); r = a[1];
    return r + 0 * n;
}
static int f23(int n)
{
    register int r;
    int a[3]; a[0] = a[1] = 256; r = a[0] + a[1];
    return r + 0 * n;
}
static int f24(int n)
{
    register int r;
    int x; x = 7; { int a[3]; again: a[1] = x; if (x == 7) { x = 700; goto again; } r = a[1]; }
    return r + 0 * n;
}
int late = 700;
int main(void)
{
    printf("%d %d %d %d %d\n", f0(1), f1(1), f2(1), f3(1), f4(1));
    printf("%d %d %d %d %d\n", f5(1), f6(1), f7(1), f8(1), f9(1));
    printf("%d %d %d %d %d\n", f10(1), f11(1), f12(1), f13(1), f14(1));
    printf("%d %d %d %d %d\n", f15(1), f16(1), f17(1), f18(1), f19(1));
    printf("%d %d %d %d %d\n", f20(1), f21(1), f22(1), f23(1), f24(1));
    return 0;
}
