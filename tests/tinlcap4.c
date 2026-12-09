/*
 * tinlcap4.c - regression test: a global array, struct member, address,
 * assignment and increment inside an inlined callee body use the callee's
 * file-scope object, not a caller local of the same name (see tinlcap1.c).
 * Expected output comes from the host compiler. run2 declares a local array
 * and struct named like the globals, and reads them directly too.
 */
#include <stdio.h>

int ga[4] = { 1, 2, 3, 4 };
struct P {
    int a;
    int b;
} gp = { 10, 20 };
int gc = 0;
int gv = 5;

static inline int idx(int i)
{
    return ga[i];
}

static inline int mem(int k)
{
    return k ? gp.a : gp.b;
}

static inline int adr(int k)
{
    int *p = &gv;
    return *p + k;
}

static inline int inc(int k)
{
    gc += k;
    return gc;
}

static inline int asg(int k)
{
    gv = k;
    return gv;
}

int run(int n)
{
    int ga = 100;
    int gp = 200;
    int gc = 300;
    int gv = 400;
    int r = idx(n) + mem(n) + adr(n) + inc(n) + asg(n);
    return r + ga + gp + gc + gv;
}

int run2(int n)
{
    int ga[2];
    struct P gp;
    ga[0] = 7;
    ga[1] = 8;
    gp.a = 1;
    gp.b = 2;
    return idx(n) + mem(1) + mem(0) + ga[n] + gp.a + gp.b;
}

int main(void)
{
    printf("%d %d\n", run(1), run2(1));
    printf("%d %d\n", gc, gv);
    return 0;
}
