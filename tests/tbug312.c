/* BUG-312: a comma after the last value of a member array without braces of its
 * own, in a static initializer. */
#include <stdint.h>
#include <stdio.h>

struct S { int8_t a[2]; int8_t b; };
struct G { int8_t a[2][3]; };
struct S g[2] = { 1, 2, 3, 4, };
struct G h[][1] = { { { 35, 89, 59, } } };

int main(void)
{
    static struct S s[2] = { { 1, 2, 3 }, { 4, 5, }, };
    static struct G t = { 1, 2, 3, 4, };

    printf("%d %d %d\n", g[0].b, g[1].a[0], g[1].a[1]);
    printf("%d %d %d\n", (int)(sizeof h / sizeof h[0]), h[0][0].a[0][2], h[0][0].a[1][0]);
    printf("%d %d %d %d\n", s[1].a[1], s[1].b, t.a[1][0], t.a[1][1]);
    return 0;
}
