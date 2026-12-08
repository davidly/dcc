/* tmdarr3: multi-dimensional arrays of structs with nested brace initializers
 * (BUG-109): `struct P w[2][2] = { {{1, 2}, {3, 4}}, {{5, 6}, {7, 8}} }`,
 * partial rows, `[i][j]` and `[i][j].m` designators, an omitted outer
 * dimension and a three-dimensional array, for local, static and file-scope
 * arrays. A sized file-scope or static array reads each brace group as one row
 * (`{ {1, 2}, {3, 4} }` fills w[0][0] and w[1][0]). A brace after brace-elided
 * items opens the next element of the innermost open subarray. */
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

struct P1 {
    int16_t a;
};

struct P2 {
    int16_t a;
    int16_t b;
};

struct WM {
    struct P2 p[2][2];
    int16_t k;
};

static void dump1(const char *label, const void *p, int n)
{
    const int16_t *q = p;
    int i;

    printf("%s", label);
    for (i = 0; i < n; ++i)
        printf(" %d", (int)q[i]);
    printf("\n");
}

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
/* A sized array reads each brace group as one row (brace elision inside it). */
struct P g_gr[2][2] = { { 1, 2 }, { 3, 4 } };
struct P g_gr4[2][2] = { { 1, 2, 3, 4 }, { 5, 6 } };
struct P g_elide[2][2] = { 1, 2, 3, 4, 5, 6, 7 };
struct P g_mix[2][2] = { { { 1, 2 } }, { { 3, 4 }, { 5, 6 } } };
struct P g_cuber[2][2][2] = { { { 1, 2 }, { 3, 4 } }, { 5, 6, 7, 8 } };
/* A brace after brace-elided items opens the next element of the innermost
 * subarray still open, not a new row. */
struct P1 g_mid3[2][2][2] = { { 5, { 6 }, { { 9 } } } };
struct P1 g_mid2[3][3] = { 1, { 2 }, 3, { { 4 } }, { { 5 }, 6, { 7 } } };
struct P1 g_midd[2][2] = { 1, { .a = 2 }, 3, { 4 } };
struct WM g_wm = { { 1, 2, { 3, 4 }, { 5, 6 } }, 7 };
/* The same rule for arrays of scalars and for the extent of an omitted
 * dimension. */
struct SM {
    int16_t a;
    int16_t m[2];
};

typedef int16_t grid23[2][3];

int16_t g_sc3[3][2][2] = { 1, 2, { 3, 4 }, { 5, 6 } };
int16_t g_sc2[1][3] = { 1, { 2 }, 3 };
int16_t g_scu[][2][3] = { 1, 2, 3, { 4, 5, 6 }, 7, 8, 9, 10, 11, 12 };
struct SM g_smu[] = { 1, { 6, 7 }, { 8 } };

int main(void)
{
    struct P elide[2][2] = { 1, 2, 3, 4, 5, 6, 7 };
    struct P mix[2][2] = { { { 1, 2 } }, { { 3, 4 }, { 5, 6 } } };
    static struct P sgr[2][2] = { { 1, 2 }, { 3, 4 } };
    static struct P sgr4[2][2] = { { 1, 2, 3, 4 }, { 5, 6 } };
    static struct P selide[2][2] = { 1, 2, 3, 4, 5, 6, 7 };
    static struct P scuber[2][2][2] = { { { 1, 2 }, { 3, 4 } }, { 5, 6, 7, 8 } };
    static struct P1 smid3[2][2][2] = { { 5, { 6 }, { { 9 } } } };
    static struct P1 smid2[3][3] = { 1, { 2 }, 3, { { 4 } }, { { 5 }, 6, { 7 } } };
    struct WM lwm = { { 1, 2, { 3, 4 }, { 5, 6 } }, 7 };
    int16_t l_sc3[3][2][2] = { 1, 2, { 3, 4 }, { 5, 6 } };
    int16_t l_scd[3][2][2] = { 1, 2, { 3, 4 }, { [1][1] = 7 } };
    int16_t l_sc2[1][3] = { 1, { 2 }, 3 };
    int16_t l_scu[][2][3] = { 1, 2, 3, { 4, 5, 6 }, 7 };
    struct SM l_smu[] = { 1, { 6, 7 }, { 8 } };
    grid23 l_gu[] = { 1, 2, 3, { 4, 5, 6 }, 7 };
    static int16_t s_sc3[3][2][2] = { 1, 2, { 3, 4 }, { 5, 6 } };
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
    dump("g_gr", &g_gr[0][0], 4);
    dump("g_gr4", &g_gr4[0][0], 4);
    dump("g_elide", &g_elide[0][0], 4);
    dump("g_mix", &g_mix[0][0], 4);
    dump("g_cuber", &g_cuber[0][0][0], 8);
    dump("elide", &elide[0][0], 4);
    dump("mix", &mix[0][0], 4);
    dump("sgr", &sgr[0][0], 4);
    dump("sgr4", &sgr4[0][0], 4);
    dump("selide", &selide[0][0], 4);
    dump("scuber", &scuber[0][0][0], 8);
    dump1("g_mid3", &g_mid3[0][0][0], 8);
    dump1("g_mid2", &g_mid2[0][0], 9);
    dump1("g_midd", &g_midd[0][0], 4);
    dump1("g_wm", &g_wm, 9);
    printf("g_wm.k %d\n", (int)g_wm.k);
    dump1("smid3", &smid3[0][0][0], 8);
    dump1("smid2", &smid2[0][0], 9);
    dump1("lwm", &lwm, 9);
    printf("lwm.k %d\n", (int)lwm.k);
    dump1("g_sc3", &g_sc3[0][0][0], 12);
    dump1("g_sc2", &g_sc2[0][0], 3);
    dump1("g_scu", &g_scu[0][0][0], (int)(sizeof g_scu / 2));
    dump1("g_smu", g_smu, (int)(sizeof g_smu / 2));
    dump1("l_sc3", &l_sc3[0][0][0], 12);
    dump1("l_scd", &l_scd[0][0][0], 12);
    dump1("l_sc2", &l_sc2[0][0], 3);
    dump1("l_scu", &l_scu[0][0][0], (int)(sizeof l_scu / 2));
    dump1("l_smu", l_smu, (int)(sizeof l_smu / 2));
    dump1("l_gu", &l_gu[0][0][0], (int)(sizeof l_gu / 2));
    dump1("s_sc3", &s_sc3[0][0][0], 12);
    return 0;
}
