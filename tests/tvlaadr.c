/* Rows of multi-dimensional arrays as store targets, addresses and callees,
 * also behind ?: and the comma operator. */
#include <stdint.h>
#include <stdio.h>

typedef int (*Fn)(int);
typedef struct { int a; char b[2]; } Rec;

static int one(int x) { return x + 1; }
static int two(int x) { return x + 2; }
static int a, *pa = &a, *pb = &a;
static Fn table[2][2] = { { one, two }, { two, one } };

static void stores(int n)
{
    int **v[n][2];
    Fn f[n][2];

    v[0][0] = &pb;
    **v = &pa;
    f[0][0] = one;
    **f = two;
    *&**(f + 1) = one;
    printf("%d %d %d", v[0][0] == &pa, f[0][0](4), f[1][0](4));
    {
        Fn f[n];

        f[0] = one;
        *f = two;
        printf(" %d\n", f[0](5));
    }
}

static void calls(int n, int pick)
{
    Fn v[n][2], other = two, *q = &other;

    v[0][0] = one;
    v[1][1] = two;
    printf("%d", (*(pick ? &**v : q))(5));
    printf(" %d", (*(pick ? &*(*(v + 1) + 1) : q))(5));
    printf(" %d", (*(pick ? &table[1][1] : *table))(5));
    printf(" %d", (*(pick ? &other : q))(5));
    printf(" %d\n", (pick ? &table[1][0] : *table)[1](5));
}

static void rows(int n, int i)
{
    static Rec z[6];
    Rec *v[n][3];
    int16_t c[2][2][3];
    int16_t (*r)[3];
    int k;

    for (k = 0; k < 6; k++) {
        z[k].a = k * 10;
        v[k / 3][k % 3] = z + k;
    }
    for (k = 0; k < 12; k++)
        c[k / 6][k / 3 % 2][k % 3] = k;
    printf("%d", ((i, *v + 1) + 1)[0]->a);
    printf(" %d", (*((i ? *v + 1 : *v) + 1))->a);
    r = &(i ? c[1] : *c)[1];
    printf(" %d", (*r)[2]);
    r = &*((i, c[0]) + 1);
    printf(" %d\n", (*r)[1]);
}

int main(void)
{
    stores(2);
    calls(2, 1);
    calls(2, 0);
    rows(2, 1);
    return 0;
}
