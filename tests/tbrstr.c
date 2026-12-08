/* Braced string initializers of char arrays (C99 6.7.8p14):
 * `char s[5] = {"abcd"}` for file-scope, local, static local and compound
 * literal arrays, sized and unsized, exact fit, zero fill, signed/unsigned
 * elements, struct members and rows of two-dimensional arrays. */
#include <stdio.h>
#include <stdint.h>

struct S {
    char n[5];
    int16_t v;
};

char g1[5] = {"abcd"};
char g2[] = {"abcd"};
unsigned char g3[6] = {"xy"};
signed char g4[] = {"hello" " w"};
static char g5[4] = {"abcd"};
char g6[3] = {"a", };
char gm[2][4] = {"ab", {"cd"}};
char gm2[][4] = {{"ab"}, "cd", {"ef"}};
struct S gs = { {"abcd"}, 7 };
struct S gsa[2] = { {{"ab"}, 1}, {{"cd"}, 2} };

struct M {
    char m[2][3];
    int16_t x;
};

struct M gt1 = { {{"ab"}, {"cd"}}, 7 };
struct M gt2 = { {"ab", "cd"}, 8 };
struct M gt3 = { {{"ab"}, "cd"}, 9 };

static void dump(const char *tag, const char *p, int n)
{
    int i;

    printf("%s:", tag);
    for (i = 0; i < n; i++)
        printf(" %d", p[i]);
    printf("\n");
}

int main(void)
{
    char s[5] = {"abcd"};
    char u[] = {"abcd"};
    unsigned char us[6] = {"xy"};
    signed char ss[] = {"hi"};
    char f[4] = {"abcd"};
    char z[8] = {"ab" "cd", };
    static char t[5] = {"wxyz"};
    static char tu[] = {"wxyz"};
    static char tf[4] = {"abcd"};
    char *p = (char[5]){"wxyz"};
    char *q = (char[]){"abcd"};
    unsigned char *r = (unsigned char[6]){"ab"};
    char *e = (char[4]){"abcd"};
    struct S ls = { {"wxyz"}, 9 };
    struct S lsa[2] = { {{"ab"}, 1}, {{"cd"}, 2} };
    char lm[2][4] = {{"ab"}, "cd"};
    char lm2[][4] = {{"ab"}, "cd", {"ef"}};
    char (*cm)[4] = (char[2][4]){{"xy"}, {"zw"}};

    printf("%s %s %s %s\n", s, u, (char *)us, (char *)ss);
    printf("%d %d %d %d\n", (int)sizeof(s), (int)sizeof(u), (int)sizeof(us),
           (int)sizeof(ss));
    dump("f", f, 4);
    dump("z", z, 8);
    printf("%s %s %s %s %s\n", t, tu, p, q, (char *)r);
    dump("r", (char *)r, 6);
    dump("e", e, 4);
    dump("tf", tf, 4);
    printf("%d %d %d\n", (int)sizeof(t), (int)sizeof(tu),
           (int)sizeof((char[]){"abcd"}));
    printf("%d %d\n", (int)sizeof((char[5]){"wxyz"}),
           (int)sizeof((unsigned char[]){"ab", }));
    printf("%s %s %s %s\n", g1, g2, (char *)g3, (char *)g4);
    printf("%d %d %d %d\n", (int)sizeof(g1), (int)sizeof(g2), (int)sizeof(g3),
           (int)sizeof(g4));
    dump("g3", (char *)g3, 6);
    dump("g5", g5, 4);
    dump("g6", g6, 3);
    printf("%s %s %s %s %d\n", gm[0], gm[1], gm2[0], gm2[2], (int)sizeof(gm2));
    printf("%s %d %s %d\n", gs.n, gs.v, ls.n, ls.v);
    printf("%s %s %s %s\n", gsa[0].n, gsa[1].n, lsa[0].n, lsa[1].n);
    printf("%s %s %s %s %d\n", lm[0], lm[1], lm2[1], cm[1], (int)sizeof(lm2));
    printf("%d %d %d %d %d %d %d\n", gt1.m[0][0], gt1.m[0][1], gt1.m[0][2],
           gt1.m[1][0], gt1.m[1][1], gt1.m[1][2], gt1.x);
    printf("%d %d %d %d %d %d %d\n", gt2.m[0][0], gt2.m[0][1], gt2.m[0][2],
           gt2.m[1][0], gt2.m[1][1], gt2.m[1][2], gt2.x);
    printf("%d %d %d %d %d %d %d\n", gt3.m[0][0], gt3.m[0][1], gt3.m[0][2],
           gt3.m[1][0], gt3.m[1][1], gt3.m[1][2], gt3.x);
    return 0;
}
