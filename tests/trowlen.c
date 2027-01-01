/* A function that changes n still steps over the rows of `p[][n]` (BUG-416). */
#include <stdio.h>
#include <stdint.h>

static int before(int16_t n, int16_t p[][n])
{
    int16_t *q = p[1] + 2;
    int16_t r = *q;

    while (n-- > 0)
        r++;
    return r;
}

static int after(int n, int16_t p[][n]) { n--; return p[1][0] * 100 + *p[2]; }
static int through(uint8_t n, int16_t p[][n]) { uint8_t *c = &n; *c = 1; return p[1][1] * 100 + (int)(sizeof p[0]); }
static int prefix(int n, int16_t p[][n]) { --(n); ++p; return p[0][0] * 100 + (int)(&p[1] - p); }
static int pair(int n, int m, int16_t p[][n], int16_t q[][m]) { m = n = 0; return p[1][0] * 100 + q[1][0] + n; }
static int bounds(int n, int16_t p[][n], int16_t q[n++]) { return p[1][0] * 100 + q[0] * 10 + n; }
static int later(int n, int16_t q[n++], int16_t p[][n]) { return p[1][0] * 100 + q[0] * 10 + n; }
static int old(n, p) int n; int16_t p[][n]; { int32_t s = 0; for (; n > 0; --n) s += p[1][n - 1]; return (int)s; }
static int unchanged(int n, int16_t p[][n]) { return (n & 1) + sizeof(n) * 0 + *p[1]; }

int main(void)
{
    static int16_t m[3][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 }, { 9, 10, 11, 12 } };

    printf("%d %d %d %d\n", before(4, m), after(4, m), through(4, m), prefix(4, m));
    printf("%d %d %d\n", pair(4, 3, m, (int16_t (*)[3])m), bounds(4, m, m[0]), later(3, m[0], m));
    printf("%d %d\n", old(4, m), unchanged(4, m));
    return 0;
}
