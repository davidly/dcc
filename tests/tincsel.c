/* A step by one of `*(c ? &a : &b)` whose result is not used (BUG-402). */
#include <stdio.h>
#include <stdint.h>

typedef struct { char c; int16_t n; } Rec;
static int16_t g[4] = { 10, 20, 30, 40 };
static char cg[4] = { 1, 2, 3, 4 };

static void step(int16_t z)
{
    int16_t a = 1, b = 2, *p = g + 1;
    char c = 5, d = 6;
    Rec r, s;
    long l = 100000, m = 200000;
    float f = 1.5f, h = 2.5f;

    r.c = s.c = 7;
    r.n = s.n = 9;
    ++*(z ? &a : &b);
    --*(z ? &b : &a);
    (*(z ? &c : &d))++;
    *(z ? &d : &c) += 1;
    ++(z ? &r : &s)->n;
    --(*(z ? &s : &r)).c;
    ++*(z ? p : p + 1);
    (*(z ? cg : cg + 3))--;
    ++*(z ? &l : &m);
    ++*(z ? &f : &h);
    printf("%d %d %d %d %d %d %d %d\n", a, b, c, d, r.n, s.n, r.c, s.c);
    printf("%ld %ld %d %d\n", l, m, (int)(f * 2), (int)(h * 2));
}

int main(void)
{
    int i;

    step(0);
    step(1);
    for (i = 0; i < 4; ++i)
        ++*(i & 1 ? &g[0] : i ? &g[3] : &g[1]);
    printf("%d %d %d %d\n", g[0], g[1], g[2], g[3]);
    printf("%d %d %d %d\n", cg[0], cg[1], cg[2], cg[3]);
    return 0;
}
