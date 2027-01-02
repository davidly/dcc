/* Pointers to an array of a typedef'd pointer to an array (BUG-440), and rows
 * whose length is an offsetof. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef int16_t (*Fp)(int16_t);
typedef Fp (*FR)[2];
typedef int16_t *(*R)[2];
typedef int16_t (*I)[2];
struct s { int8_t a[3]; int8_t b; };

static int16_t f1(int16_t x) { return x * 7; }
static int16_t f2(int16_t x) { return x * 14; }

Fp fa[2] = { f1, f2 };
FR fr[3] = { &fa, &fa, &fa };
int16_t x[3] = { 5, 6, 7 };
int16_t *t[2] = { x, x + 1 };
R r[3] = { &t, &t, &t };
R rr[2][3] = { { &t, &t, &t }, { &t, &t, &t } };
int16_t m[3][2] = { { 1, 2 }, { 3, 4 }, { 5, 6 } };
I ii[3] = { m, m + 1, m + 2 };
I *pi[3] = { ii, ii + 1, ii + 2 };
int16_t g[4][3] = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 }, { 10, 11, 12 } };
int16_t (*pg)[offsetof(struct s, b)] = g;

static int16_t parameter(FR (*p)[3]) { return (*p)[1][0][1](4); }
static int16_t old_style(p, q) FR (*p)[3]; R (*q)[3]; { return (*p)[1][0][1](4) + (**q)[0][1][0]; }
static inline int16_t inlined(FR (*p)[3], I (*q)[3]) { return (**p)[0][1](3) + q[0][1][0][1]; }
static int16_t pointers(I *(*q)[3], I (*w)[]) { return (*q)[1][1][0][1] * 10 + (*w)[1][0][1]; }

static int16_t offsets(int16_t (*q)[offsetof(struct s, b)], int16_t p[][offsetof(struct s, b)])
{
    return q[1][0] * 100 + (*(p + 2))[1];
}

int main(void)
{
    FR (*l)[3] = &fr;
    R (*lr)[3] = &r;
    static FR (*sl)[3] = &fr;
    static R (*sr)[2][3] = &rr;
    I (*li)[3] = &ii;
    I (*lu)[] = &ii;
    R (*l2)[3] = rr;
    I *(*lp)[3] = &pi;
    int16_t (*lo)[offsetof(struct s, b)] = g;
    static int16_t (*so)[offsetof(struct s, b)] = g + 1;
    int16_t la[offsetof(struct s, b)];

    printf("%d %d\n", (**l)[0][1](4), parameter(&fr));
    printf("%d %d %d\n", old_style(&fr, &r), inlined(&fr, &ii), pointers(&pi, &ii));
    printf("%d %d %d\n", (**lr)[0][1][0], (**sl)[0][1](4), (*sr)[1][2][0][1][1]);
    printf("%d %d %d %d\n", (*li)[2][0][1], (*lu)[1][0][1], l2[1][2][0][1][1], (*lp)[1][1][0][0]);
    printf("%d %d\n", l[0][2][0][1](4), (int)(sizeof *li / sizeof(char *)));
    printf("%d %d %d\n", pg[1][0], (int)(sizeof pg[0] / sizeof g[0][0]), (int)(&pg[2] - pg));
    pg[1][1]++;
    printf("%d %d %d %d\n", **(pg + 2), (*(lo + 1))[0], lo[1][1], so[1][2]);
    printf("%d %d\n", offsets(g, g), (int)(sizeof la / sizeof la[0]));
    return 0;
}
