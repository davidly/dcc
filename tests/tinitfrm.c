/* Local initializer forms: omitted array dimensions counted from designators,
 * multi-dimensional rows, string rows of char arrays, non-constant bit-field
 * elements next to constant ones, and a [i].member designator chain in a
 * file-scope struct initializer. */
#include <stdio.h>
#include <stdint.h>

struct m { int32_t a, b; };
struct o { struct m in; int32_t c; struct m two[2]; };
struct bf { unsigned a : 3; unsigned b : 5; int32_t n; };
struct bg { unsigned p : 4; unsigned q : 4; unsigned r : 4; int16_t t; };

static struct o g1 = { .two = { [1].b = 8, [0].a = 3 } };
static struct m g2[3] = { [2].b = 5, [0].a = 1 };

static int32_t sum_rows(int32_t a[][2], int rows)
{
    int32_t s = 0;
    int i;
    for (i = 0; i < rows; ++i)
        s = s * 10 + a[i][0] + a[i][1];
    return s;
}

static int32_t f_desig_struct(void)
{
    struct m a[] = { [1] = { 3, 4 } };
    return (int32_t)(sizeof a / sizeof a[0]) * 100 + a[0].b * 10 + a[1].b;
}

static int32_t f_desig_scalar(void)
{
    int32_t a[] = { [3] = 1 };
    int32_t b[] = { 5, [4] = 6, 7, [1] = 9 };
    return (int32_t)(sizeof a / sizeof a[0]) * 1000 + (int32_t)(sizeof b / sizeof b[0]) * 100 +
           a[0] + a[3] + b[1] + b[4] + b[5];
}

static int32_t f_rows(void)
{
    int32_t g[][2] = { { 1, 2 }, { 3, 4 }, { 5, 6 } };
    int32_t h[][2] = { 1, 2, 3 };
    int32_t k[][3] = { [2] = { 7, 8 }, { 1 } };
    int32_t d[][2] = { [1] = 5 };
    return sum_rows(g, 3) + (int32_t)(sizeof g / sizeof g[0]) * 1000 +
           (int32_t)(sizeof h / sizeof h[0]) * 10000 + h[1][0] + h[1][1] +
           (int32_t)(sizeof k / sizeof k[0]) * 100000L + k[2][1] + k[3][0] + k[0][0] +
           (int32_t)(sizeof d / sizeof d[0]);
}

static int32_t f_struct_forms(void)
{
    struct m x = { 5, 6 };
    struct m a[] = { x, x, { 1, 2 } };
    struct m e[] = { 1, 2, 3, 4 };
    struct m f[] = { { 1 }, { 2 }, { 3 } };
    struct m g[] = { 1, 2, 3 };
    return (int32_t)(sizeof a / sizeof a[0]) * 10000 + a[2].b * 1000 +
           (int32_t)(sizeof e / sizeof e[0]) * 100 + e[1].b * 10 +
           (int32_t)(sizeof f / sizeof f[0]) + (int32_t)(sizeof g / sizeof g[0]) * 100000L +
           g[1].b + f[2].b;
}

static void f_strings(void)
{
    char t[2][4] = { "ab", "cd" };
    char u[][5] = { "x", "yz", "uvwx" };
    char v[3][3] = { "ab", { 'c', 'd' }, "e" };
    printf("%s %s|%d %s %s %s|%s %s %s\n", t[0], t[1],
           (int)(sizeof u / sizeof u[0]), u[0], u[1], u[2], v[0], v[1], v[2]);
}

static void f_bits(int i)
{
    struct bf t = { i + 1, 2, 7 };
    struct bf u = { 1, i + 2, 8 };
    struct bg w = { i, 3, i + 4, 9 };
    printf("%u %u %ld|%u %u %ld|%u %u %u %d\n", (unsigned)t.a, (unsigned)t.b, (long)t.n,
           (unsigned)u.a, (unsigned)u.b, (long)u.n,
           (unsigned)w.p, (unsigned)w.q, (unsigned)w.r, (int)w.t);
}

int main(void)
{
    printf("%ld %ld\n", (long)g1.two[1].b, (long)g1.two[0].a);
    printf("%ld %ld %ld\n", (long)g2[0].a, (long)g2[1].a, (long)g2[2].b);
    printf("%ld\n", (long)f_desig_struct());
    printf("%ld\n", (long)f_desig_scalar());
    printf("%ld\n", (long)f_rows());
    printf("%ld\n", (long)f_struct_forms());
    f_strings();
    f_bits(1);
    f_bits(2);
    return 0;
}
