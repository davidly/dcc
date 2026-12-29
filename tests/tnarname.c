/* BUG-375: an int in a byte, when a name means two objects, a call changes a
 * static, an outer function is hidden, or the arithmetic is wider than an int. */
#include <stdint.h>
#include <stdio.h>
struct S { int a, b; };
static int seven(void) { return 7; }
static int big(void) { return 700; }
static int f0(int n)
{
    register int r;
    int m; m = 9; r = 0; while (m > 6) { m--; { int m = 3; r = m - 5; } }
    return r + 0 * n;
}
static int f1(int n)
{
    register int r;
    int m; m = 9; { static int m; r = m - 5; }
    return r + 0 * n;
}
static int f2(int n)
{
    register int r;
    int m; r = 0; for (m = 9; m > 6; m--) { int m = 3; r = m - 5; }
    return r + 0 * n;
}
static int f3(int n)
{
    register int r;
    static int s; s = 9; if (n) f3(0); r = s - 5; s = 1;
    return r + 0 * n;
}
static int f4(int n)
{
    register int r;
    int (*seven)(void); seven = big; r = seven();
    return r + 0 * n;
}
static int f5(int n)
{
    register int r;
    int16_t x, y; y = -1; x = 5; y = 20000; x = y + 30000L; r = x % 7;
    return r + 0 * n;
}
static int f6(int n)
{
    register int r;
    struct S s; s = (struct S){ r = 300, 2 }; r += s.b;
    return r + 0 * n;
}
static int f7(int n)
{
    register int r;
    _Bool b; b = 2; r = b;
    return r + 0 * n;
}
static int f8(int n)
{
    register int r;
    int k; k = 0; r = 0; switch (n) { case 1: while (k > 0) { case 2: k--; r = k; } } r = k - 1;
    return r + 0 * n;
}
int main(void)
{
    printf("%d %d %d %d %d\n", f0(1), f1(1), f2(1), f3(1), f4(1));
    printf("%d %d %d %d %d\n", f5(1), f6(1), f7(1), f8(1), seven());
    return 0;
}
