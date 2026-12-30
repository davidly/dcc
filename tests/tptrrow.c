/* A pointer to a pointer to a row, and arrays of row pointers, keep the row at
 * its own depth (BUG-277, BUG-337, BUG-355, BUG-356, BUG-367). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef int16_t row[3];
typedef row *Rp;
typedef int16_t (*R)[3];
typedef Rp *Rpp;
typedef struct { int16_t x, y; } St;
typedef St srow[2];

int16_t a[4][3] = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 }, { 10, 11, 12 } };
int8_t h[3][5];
St s[2][2] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } };
char *names[2][2] = { { "ab", "cd" }, { "ef", "gh" } };
row *q0;
row **gp;
R gt[2];
int16_t (*table[2])[3] = { a, a + 1 };
int one = 1;

static int off(const void *p) { return (int)((const char *)p - (const char *)a); }

static int two(row **p)
{
    int16_t *z = **p;
    int16_t *w;

    w = *p[0];
    return z[1] * 100 + (**p)[2] * 10 + w[0] + ***p + (*p)[1][1] + p[0][2][0];
}

static int arr(int16_t (*p[2])[3], row *t[])
{
    return p[1][1][2] * 100 + (*p[1])[0] + off(p[1] + 1) + off(*t + one) + (*t[1])[1];
}

static int step(int16_t (*p[])[3]) { p++; return p == table + 1; }
static int deep(row ***p) { return (***p)[1] * 100 + off(**p + 1) + (**p)[1][2]; }

int main(void)
{
    Rp *lp = &q0, lt[2], *lpp[1];
    static Rpp sp;
    row **ld;
    srow *st[2];
    int8_t (*c[2])[5];
    int8_t copy[5];
    char *(*r)[2] = names;
    char *n;

    q0 = a;
    gp = &q0;
    sp = &q0;
    lt[0] = gt[0] = a;
    lt[1] = gt[1] = a + 1;
    printf("%d %d %d\n", two(&q0), (**gp)[1], (**lp)[2] + (*sp)[2][1]);
    printf("%d %d %d\n", *gt == a, *(gt + one) == a + 1, gt[1] > *gt);
    printf("%d %d %d\n", arr(lt, lt), arr(table, gt), step(table));
    (*gp)++;
    ++*sp;
    printf("%d %d\n", off(q0), off(*lp - 1));
    table[0]++;
    lt[one] += 2;
    printf("%d %d %d\n", off(table[0]), off(lt[1]), off(&lt[1][-1][2]));
    lpp[0] = lt;
    ld = lt;
    printf("%d %d\n", deep(&ld), (*lpp[0])[1][one]);
    printf("%d ", off(*ld++));
    printf("%d\n", off(*ld));

    st[0] = s;
    st[1] = s + 1;
    (*st[1])->y = 9;
    printf("%d %d %d\n", (*st[1])[1].x, st[0][1][0].y, (*st[0] + 1)->x);
    c[0] = h;
    c[1] = h + 1;
    memset(h, 1, sizeof h);
    memset(c[1][1], 7, sizeof c[1][1]);
    memcpy(copy, c[1][1], sizeof *c[1]);
    printf("%d %d %d %d\n", copy[4], c[1][1][0], c[1][0][4], (int)(sizeof c[1][0] + sizeof **c));
    n = (*r++)[1];
    printf("%s ", n);
    n = **r;
    printf("%s %s\n", n, *(&*r)[0]);
    return 0;
}
