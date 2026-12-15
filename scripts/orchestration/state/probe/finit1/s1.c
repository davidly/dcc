#include <stdio.h>

struct S { short a; short m[2]; };
typedef short grid[2][3];

short g1[3][2][2] = { 1, 2, { 3, 4 }, { 5, 6 } };
short g2[1][3] = { 1, { 2 }, 3 };
short g3[2][2][2] = { { 1, 2, { 3 } }, { 4, { 5 }, 6 } };
short g4[][2][3] = { 1, 2, 3, { 4, 5, 6 }, 7, 8, 9, 10, 11, 12 };
struct S gs[] = { 1, { 6, 7 }, { 8 } };

static void dump(const char *l, const short *p, int n)
{
    int i;

    printf("%s", l);
    for (i = 0; i < n; ++i)
        printf(" %d", p[i]);
    printf("\n");
}

int main(void)
{
    short v1[3][2][2] = { 1, 2, { 3, 4 }, { 5, 6 } };
    short v2[3][2][2] = { 1, 2, { 3, 4 }, { [1][1] = 7 } };
    short v3[1][3] = { 1, { 2 }, 3 };
    short v4[][2][3] = { 1, 2, 3, { 4, 5, 6 }, 7 };
    struct S s4[] = { 1, { 6, 7 }, { 8 } };
    grid t4[] = { 1, 2, 3, { 4, 5, 6 }, 7 };
    static short sv[3][2][2] = { 1, 2, { 3, 4 }, { 5, 6 } };

    dump("g1", &g1[0][0][0], 12);
    dump("g2", &g2[0][0], 3);
    dump("g3", &g3[0][0][0], 8);
    dump("g4", &g4[0][0][0], (int)(sizeof g4 / 2));
    dump("gs", (short *)gs, (int)(sizeof gs / 2));
    dump("v1", &v1[0][0][0], 12);
    dump("v2", &v2[0][0][0], 12);
    dump("v3", &v3[0][0], 3);
    dump("v4", &v4[0][0][0], (int)(sizeof v4 / 2));
    dump("s4", (short *)s4, (int)(sizeof s4 / 2));
    dump("t4", &t4[0][0][0], (int)(sizeof t4 / 2));
    dump("sv", &sv[0][0][0], 12);
    return 0;
}
