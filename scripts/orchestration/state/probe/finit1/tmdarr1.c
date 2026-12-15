/*
 * tmdarr1.c - multi-dimensional array designators (BUG-107).
 *
 * A designator can name an element of a multi-dimensional array through a
 * chain of subscripts (`[1][0] = 3`), at file scope and in a function, and
 * the elements after it continue in order.  Rows that no initializer names
 * are zero-filled; an omitted first extent comes from the largest designator.
 */
#include <stdio.h>
#include <stdint.h>

static void dump(const char *name, const int16_t *p, int n)
{
    int i;

    printf("%s:", name);
    for (i = 0; i < n; ++i)
        printf(" %d", (int)p[i]);
    printf("\n");
}

static void dumpc(const char *name, const char *p, int n)
{
    int i;

    printf("%s:", name);
    for (i = 0; i < n; ++i)
        printf(" %d", (int)p[i]);
    printf("\n");
}

static int16_t ga[2][2] = { [1][0] = 3 };
static int16_t gb[3][2] = { [1][0] = 3, 4, 5 };
static int16_t gc[3][2] = { [0][1] = 1, [2][0] = 2, [1] = { 7 } };
int16_t gd[][2] = { [2][1] = 9 };
static const int16_t ge[][3] = { [1][2] = 6, 7, [0][0] = 1 };
static int16_t g3[2][2][2] = { [1][0][1] = 5, [0][1] = { 6 }, 8 };
static int16_t gm[3][2] = { 1, 2, [2][1] = 3 };
static char gs[3][4] = { [2] = "ab", [0] = "x", [1][2] = 'z' };

int main(void)
{
    int16_t a[2][2] = { [1][0] = 3 };
    int16_t b[3][2] = { [1][0] = 3, 4, 5 };
    int16_t c[3][2] = { [0][1] = 1, [2][0] = 2, [1] = { 7 } };
    int16_t d[][2] = { [2][1] = 9 };
    const int16_t e[][3] = { [1][2] = 6, 7, [0][0] = 1 };
    int16_t t3[2][2][2] = { [1][0][1] = 5, [0][1] = { 6 }, 8 };
    int16_t m[3][2] = { 1, 2, [2][1] = 3 };
    char s[3][4] = { [2] = "ab", [0] = "x", [1][2] = 'z' };
    static int16_t sa[2][3] = { [1][1] = 4, [0][2] = 2 };

    dump("ga", &ga[0][0], 4);
    dump("gb", &gb[0][0], 6);
    dump("gc", &gc[0][0], 6);
    printf("gd rows %d\n", (int)(sizeof gd / sizeof gd[0]));
    dump("gd", &gd[0][0], 6);
    printf("ge rows %d\n", (int)(sizeof ge / sizeof ge[0]));
    dump("ge", &ge[0][0], 9);
    dump("g3", &g3[0][0][0], 8);
    dump("gm", &gm[0][0], 6);
    dumpc("gs", &gs[0][0], 12);

    dump("a", &a[0][0], 4);
    dump("b", &b[0][0], 6);
    dump("c", &c[0][0], 6);
    printf("d rows %d\n", (int)(sizeof d / sizeof d[0]));
    dump("d", &d[0][0], 6);
    printf("e rows %d\n", (int)(sizeof e / sizeof e[0]));
    dump("e", &e[0][0], 9);
    dump("t3", &t3[0][0][0], 8);
    dump("m", &m[0][0], 6);
    dumpc("s", &s[0][0], 12);
    dump("sa", &sa[0][0], 6);
    return 0;
}
