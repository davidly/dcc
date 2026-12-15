#include <stdio.h>
#include <stdint.h>

struct P { int32_t a; int32_t b; };
struct S { int16_t x; struct P p[2]; };

static void dump(const char *n, const struct P *v, int c)
{
    int i;
    printf("%s:", n);
    for (i = 0; i < c; i++) printf(" %d/%d", (int)v[i].a, (int)v[i].b);
    printf("\n");
}

int main(void)
{
    struct P w[2][2] = { [1][0].b = 3, [0][1].a = 4 };
    struct P u[2][2] = { {{1, 2}, {3, 4}}, [1][1].a = 9, [0][0].b = 8 };
    struct S s[2] = { [1].p[1].b = 5, [0].p[0].a = 6 };
    static struct P sw[2][2] = { [1][0].b = 3, [0][1].a = 4 };

    dump("w", &w[0][0], 4);
    dump("u", &u[0][0], 4);
    dump("sw", &sw[0][0], 4);
    printf("%d %d %d %d\n", (int)s[0].p[0].a, (int)s[0].p[1].b, (int)s[1].p[1].b, (int)s[1].x);
    return 0;
}
