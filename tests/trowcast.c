/* Steps of a cast to a row pointer, of a function pointer's result and of an
 * old-style parameter count rows (BUG-284, BUG-371). */
#include <stdint.h>
#include <stdio.h>

typedef int16_t row[3];
typedef int16_t grid[2][3];
typedef row *Rp;
typedef row *(*Rfp)(void);

int16_t a[4][3] = { { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 }, { 10, 11, 12 } };
int one = 1;
Rfp f;
struct S { Rfp f; Rp p; } s;

static int off(const void *p) { return (int)((const char *)p - (const char *)a); }
static int last(row *p) { return p[0][2]; }
row *result(void) { return a; }

int old(n, z, y)
    int n;
    register row *z, y;
{
    n += z[1][1] * 10 + off(z + one);
    return n + off(++z) + y[1];
}

int main(void)
{
    void *v = a + 1;
    int16_t (*l)[3] = a;
    Rp q = (Rp)a + 2;

    printf("%d %d %d\n", last((row *)a + 1), off((row *)v + one), off(1 + (Rp)v));
    printf("%d %d %d\n", off(&((row *)a)[2]), ((row *)v)[1][1], (*(row *)v)[2]);
    printf("%d %d\n", off((int16_t (*)[3])a + 3 - 1), ((grid *)a)[1][1][2]);
    printf("%d %d %d\n", (int)((row *)v - l), (int)((int16_t (*)[3])v - l), (int)(q - (Rp)v));
    s.p = (row *)((char *)a + 6) + 1;
    printf("%d %d\n", off(s.p), (int)sizeof *(row *)v);

    f = s.f = result;
    printf("%d %d %d\n", off(f() + 1), f()[1][1], (*s.f())[2]);
    q = (*f)() + one;
    printf("%d %d %d\n", off(q), off(&s.f()[2]), (int)sizeof *f());
    printf("%d\n", old(1, a, a[2]));
    return 0;
}
