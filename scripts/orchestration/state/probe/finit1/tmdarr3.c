/* tmdarr3: multi-dimensional arrays of structs with nested brace initializers
 * (BUG-109): `struct P w[2][2] = { {{1, 2}, {3, 4}}, {{5, 6}, {7, 8}} }`,
 * partial rows, `[i][j]` and `[i][j].m` designators, an omitted outer
 * dimension and a three-dimensional array, for local, static and file-scope
 * arrays. */
#include <stdio.h>
#include <stdint.h>

struct P {
    int32_t a;
    int32_t b;
};

struct Q {
    int16_t x;
    int16_t v[2];
};

static void dump(const char *label, const struct P *p, int n)
{
    int i;

    printf("%s", label);
    for (i = 0; i < n; ++i)
        printf(" %d,%d", (int)p[i].a, (int)p[i].b);
    printf("\n");
}

static void dumpq(const char *label, const struct Q *q, int n)
{
    int i;

    printf("%s", label);
    for (i = 0; i < n; ++i)
        printf(" %d:%d,%d", (int)q[i].x, (int)q[i].v[0], (int)q[i].v[1]);
    printf("\n");
}

struct P g_w[2][2] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } };
struct P g_part[2][2] = { { { 1, 2 } }, { { 5 }, { 7, 8 } } };
struct P g_des[2][2] = { [1][0] = { 3, 4 }, [0][1].b = 9 };
struct P g_row[2][2] = { [1] = { { 5, 6 }, { 7, 8 } }, [0] = { { 1, 2 } } };
struct P g_open[][2] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 } } };
struct P g_opend[][2] = { [2][1] = { 9, 9 }, [0] = { { 1, 1 } } };
struct P g_cube[2][2][2] = { { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } },
                             { { { 9, 10 }, { 11, 12 } } } };
struct Q g_q[2][2] = { { { 1, { 2, 3 } }, { 4, { 5, 6 } } }, { { 7 }, { .v[1] = 8 } } };
static const struct P g_cw[2][2] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } };

int main(void)
{
    struct P w[2][2] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } };
    struct P part[2][2] = { { { 1, 2 } }, { { 5 }, { 7, 8 } } };
    struct P des[2][2] = { [1][0] = { 3, 4 }, [0][1].b = 9 };
    struct P row[2][2] = { [1] = { { 5, 6 }, { 7, 8 } }, [0] = { { 1, 2 } } };
    struct P open[][2] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 } } };
    struct P opend[][2] = { [2][1] = { 9, 9 }, [0] = { { 1, 1 } } };
    struct P cube[2][2][2] = { { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } },
                               { { { 9, 10 }, { 11, 12 } } } };
    struct Q q[2][2] = { { { 1, { 2, 3 } }, { 4, { 5, 6 } } }, { { 7 }, { .v[1] = 8 } } };
    static struct P sw[2][2] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } };
    const struct P cw[2][2] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } };

    dump("w", &w[0][0], 4);
    dump("part", &part[0][0], 4);
    dump("des", &des[0][0], 4);
    dump("row", &row[0][0], 4);
    printf("open %d\n", (int)(sizeof open / sizeof open[0]));
    dump("open", &open[0][0], 4);
    printf("opend %d\n", (int)(sizeof opend / sizeof opend[0]));
    dump("opend", &opend[0][0], 6);
    dump("cube", &cube[0][0][0], 8);
    dumpq("q", &q[0][0], 4);
    dump("sw", &sw[0][0], 4);
    dump("cw", &cw[0][0], 4);
    printf("w[1][0].a=%d w[0][1].b=%d\n", (int)w[1][0].a, (int)w[0][1].b);

    dump("g_w", &g_w[0][0], 4);
    dump("g_part", &g_part[0][0], 4);
    dump("g_des", &g_des[0][0], 4);
    dump("g_row", &g_row[0][0], 4);
    printf("g_open %d\n", (int)(sizeof g_open / sizeof g_open[0]));
    dump("g_open", &g_open[0][0], 4);
    printf("g_opend %d\n", (int)(sizeof g_opend / sizeof g_opend[0]));
    dump("g_opend", &g_opend[0][0], 6);
    dump("g_cube", &g_cube[0][0][0], 8);
    dumpq("g_q", &g_q[0][0], 4);
    dump("g_cw", &g_cw[0][0], 4);
    return 0;
}
