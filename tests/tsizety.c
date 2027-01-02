/* sizeof of every step from a declared object to its elements, struct members of
 * more than four dimensions, and grouped type names (BUG-390, BUG-439). */
#include <stdint.h>
#include <stdio.h>

#define S(x) ((int)sizeof(x))
#define N(x) ((int)(sizeof(x) / sizeof(char *)))

typedef int16_t M3[3];
typedef int32_t *V4[2];
typedef char R7[7];
struct G {
    int8_t b[5];
    int16_t (*q[2])[4];
    int32_t *z[2][3];
    struct { int8_t u[2][3]; } in;
    struct G *nx;
};
struct F { int8_t c[2][2][2][2][2][3]; int16_t w; };

struct F ff = { { { { { { { 1, 2, 3 }, { 4, 5, 6 } } } } } }, 9 };
int32_t *gt[2];
char gsize[sizeof gt[1][0] + sizeof(char (*[3])[7]) / sizeof(char *)];

static int16_t rows(int16_t p[][3], int32_t *t[][2], char *a[], M3 m, V4 v, M3 *pm)
{
    printf("%d %d %d %d\n", N(p), S(p[0]), S(*p), S(p[1][2]));
    printf("%d %d %d %d %d\n", N(t), N(t[0]), N(t[0][1]), S(t[0][1][5]), S(**t[1]));
    printf("%d %d %d\n", N(a), N(a[1]), S(a[1][1]));
    printf("%d %d %d %d %d\n", N(m), S(m[1]), N(v), N(v[1]), S(v[1][1]));
    printf("%d %d %d\n", N(pm), S(*pm), S(pm[1][1]));
    return 0;
}

static void members(struct G *g)
{
    printf("%d %d %d %d %d\n", S(g->b), N(g->q), N(g->q[1]), S(*g->q[1]), S((*g->q[1])[2]));
    printf("%d %d %d %d\n", N(g->z), N(g->z[1]), N(g->z[1][1]), S(g->z[1][1][1]));
    printf("%d %d %d %d\n", S(g->in), S(g->in.u), S(g->in.u[1]), S(g->nx->in.u[1][2]));
}

static inline int16_t inlined(int16_t p[][3], int32_t *t[2])
{
    return S(p[0]) * 100 + S(t[1][1]) * 10 + S(*t[0]);
}

static void deep(struct F *p)
{
    int16_t i, sum = 0;

    p->c[1][0][1][1][0][2] = 7;
    for (i = 0; i < 2; ++i)
        sum = (int16_t)(sum * 10 + p->c[i][0][i][i][0][2]);
    printf("%d %d %d %d\n", sum, ff.c[0][0][0][0][1][2], ((int8_t *)&ff)[68], ff.w);
    printf("%d %d %d %d\n", S(ff.c[1]), S(p->c[1][0]), S(ff.c[1][0][1]), S(p->c[1][0][1][1]));
    printf("%d %d %d\n", S(ff.c[1][0][1][1][1]), S(**p->c), (int)(&ff.c[1][1] - &ff.c[1][0]));
}

static void names(void)
{
    char x[sizeof(char (*[3])[sizeof(R7 (*[2])[2])]) / sizeof(char *)];

    printf("%d %d %d\n", N(char (*[3])[7]), N(int16_t (*[4])(int16_t)), S(int16_t ([3])));
    printf("%d %d %d\n", N(char (*[3][2])[7]), N(M3 *(*[2])[3]), N(const char (*const [3])[7]));
    printf("%d %d %d\n", N(R7 (*)[2]), N(struct G (*[5])[2]), N(void (*[2])(void)));
    printf("%d %d %d\n", S(R7[2]), N(char (*[sizeof(char (*[2])[7]) / sizeof(char *)])[7]), S(x));
    printf("%d\n", S(gsize));
}

int main(void)
{
    int16_t a[2][3];
    int32_t *t[2][2];
    struct G g;
    char *s[2];
    char str[] = "hello";
    char table[][4] = { "ab", "cd", "ef" };

    g.nx = &g;
    {
        int8_t a[9];
        int8_t *t[3];

        printf("%d %d %d\n", S(a), S(t[1][0]), N(t));
    }
    rows(a, t, s, a[0], t[0], a);
    members(&g);
    printf("%d\n", inlined(a, t[0]));
    printf("%d %d %d %d\n", S(str), S(table), S(table[0]), S(table[1][1]));
    printf("%d %d %d %d\n", N(a + 1), N(&a), S(*&a), S(*(a + 1)));
    printf("%d %d %d\n", S((a)[1]), S(1[a]), S(*(int16_t[2][2]){ { 1 } }));
    deep(&ff);
    names();
    return 0;
}
