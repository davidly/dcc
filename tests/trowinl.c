/* Rows of the parameters and of a local of an inlined function (BUG-299, BUG-328). */
#include <stdint.h>
#include <stdio.h>

typedef int16_t row[3];
typedef int16_t grid[2][3];
typedef int16_t (*R)[3];

int16_t a[4][3] = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 }, { 10, 11, 12 } };
int8_t h[4], m[2][5];

static inline int16_t whole(void) { return (int16_t)sizeof *&h; }
static inline int16_t size(int8_t (*p)[5]) { return (int16_t)sizeof *p; }
static inline int32_t get(int16_t (*p)[3]) { return p[1][2] + (int32_t)sizeof *p; }
static inline int in_grid(grid z) { return z[1][1]; }
static inline int in_r(R z, int k) { return z[k][k] + *z[1]; }
static inline int in_grids(grid *z, int k) { return (*z)[1][0] + z[k][k][2]; }
static inline void put(row *z, int k, int v) { z[k][1] = v; }
static inline int local(row *z) { row *w = z + 1; return w[1][2]; }

int main(void)
{
    int16_t l[4][3];
    int16_t (*p)[3] = a;
    int i;

    for (i = 0; i < 12; ++i)
        l[i / 3][i % 3] = i * 2;
    printf("%d %d\n", whole(), size(m));
    printf("%ld %ld %ld\n", (long)get(a), (long)get(l), (long)get(p + 1));
    printf("%d %d %d\n", in_grid(a), in_grid(l), in_grid(p));
    printf("%d %d\n", in_r(a, 1), in_r(l + 1, 2));
    printf("%d %d\n", in_grids((void *)a, 1), in_grids((grid *)l, 1));
    put(a, 2, 80);
    put(l, i - 10, 90);
    put((row *)((char *)a + 6), 0, 50);
    printf("%d %d %d\n", a[2][1], l[2][1], a[1][1]);
    printf("%d %d\n", local(a), local(p + 1));
    return 0;
}
