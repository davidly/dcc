/* The bounds of an inner prototype are not evaluated, and a comparison of `n` is
 * not a change of it (BUG-421). A change after a subscript in a bound is made. */
#include <stdio.h>
#include <stdint.h>

static int inner(int n, int16_t p[][n], int16_t q[n++]) { int h(int n, int16_t z[n += 5]); return p[1][0] * 100 + n + sizeof(h(n, q)) * 0; }
static int callee(int n, int16_t p[][n], int (*h)(int n, int16_t z[n++])) { return p[1][0] * 100 + h(n, p[0]) * 10 + n; }
int h(int n, int16_t z[n += 5]) { return n + z[0]; }
static int equal(int n, int16_t p[][n]) { int c = 0; if (p[1][3] == n * 2) ++c; if (c == n) ++c; return c + ((c & 3) & n); }
static int at[2] = { 2, 2 };
static int element(int n, int16_t o[at[0]++], int (*h)(int n, int16_t z[n++])) { return n * 10 + at[0]; }
static int first(const int *p) { return *p; }
static int temporary(int n, int16_t o[at[0] + first((int[2]){ 2, 3 })]) { int k[2] = { 3, 4 }; return n + o[1] + k[1] + first((int[2]){ n, 1 }); }
static int many(int n, int16_t *p, int16_t a[at[0] + first(&n)], int16_t b[n++], int16_t c[n++], int16_t d[n++], int16_t e[n++], int16_t f[n++], int16_t g[n++],
                int16_t h[n++], int16_t i[n++], int16_t j[n++], int16_t k[n++], int16_t l[n++], int16_t m[n++]) { return n + p[0]; }

int main(void)
{
    static int16_t m[3][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 }, { 9, 10, 11, 12 } };
    printf("%d %d %d\n", inner(4, m, m[0]), callee(4, m, h), equal(4, m));
    printf("%d\n", element(4, m[0], h));
    printf("%d %d\n", temporary(4, m[0]), many(4, m[0], m[0], m[0], m[0], m[0], m[0], m[0], m[0], m[0], m[0], m[0], m[0], m[0], m[0]));
    return 0;
}
