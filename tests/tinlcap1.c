/*
 * tinlcap1.c - regression test: a name in an inlined callee body binds to the
 * callee's file-scope declaration, never to a same-named declaration of the
 * caller. The MIR inline clone re-resolved every callee identifier by name in
 * the caller's scope, so a caller local, parameter, static local or
 * nested-block local called like a callee global silently replaced it.
 * Expected output comes from the host compiler. Negative controls: callee
 * parameters and the callee local named like caller variables (already
 * right), and callees with a static local or a loop, which are not inlined.
 */
#include <stdio.h>

int a = 5;
int cnt = 1000;
int g = 50;
int total = 3;
int w = 6;

struct S {
    int x;
    int y;
};

static inline int addg(int x)
{
    return x + a;
}

static inline int shad(int x)
{
    int *a2 = &x;
    return *a2 + a;
}

static inline int bump(int d)
{
    return cnt + d;
}

static inline int inner(int x)
{
    return x + g;
}

static inline int outer(int y)
{
    return inner(y * 2) + g;
}

/* parameter and local named like the caller's variables: always right */
static inline int usea(int cnt)
{
    return cnt + 1;
}

static inline int useb(int d)
{
    int g = d * 2;
    return g + 1;
}

static inline int addw(int x)
{
    return x + w;
}

/* local, static local, loop and struct-member callees; the global `total` is
 * read inside them while the caller has a local of that name */
static inline int blk(int n)
{
    int t = n * 2;
    return t + total;
}

static inline int stat(int n)
{
    static int calls;
    calls++;
    return n + calls + total;
}

static inline int loop(int n)
{
    int s = 0;
    int i;
    for (i = 0; i < n; i++)
        s += total;
    return s;
}

static inline int fld(struct S *s)
{
    return s->x + s->y + total;
}

int local1(int n)
{
    int a = 10;
    int r = 0;
    {
        int x = 3;
        r += addg(x) + shad(a);
    }
    return r + n;
}

int param1(int a)
{
    return addg(a) + shad(a);
}

int statics(int n)
{
    static int cnt = 7;
    int r = bump(n);
    {
        int cnt = 20;
        r += bump(cnt);
        {
            int cnt = 300;
            r += bump(1);
        }
    }
    return r + cnt;
}

int nested(int n)
{
    int g = 1;
    int *pg = &g;
    return outer(n) + inner(*pg);
}

int controls(int n)
{
    int cnt = 100;
    int g = 7;
    struct S s;
    int total = 100;
    s.x = n;
    s.y = 2;
    return usea(cnt) + useb(g) + blk(n) + stat(n) + loop(n) + fld(&s) + total;
}

/* the caller's block local is the argument itself, in a loop and a switch */
int blocks(int n)
{
    int i;
    int r = 0;
    for (i = 0; i < 2; i++) {
        int w = 20 + i;
        r += addw(w);
        {
            int w = 300;
            r += addw(w - 299) + w;
        }
        r += w;
    }
    switch (n) {
    case 1: {
        int w = 9;
        r += addw(w);
        break;
    }
    default:
        r += addw(n);
    }
    return r;
}

int main(void)
{
    printf("%d\n", local1(1));
    printf("%d\n", param1(2));
    printf("%d\n", statics(2));
    printf("%d\n", nested(3));
    printf("%d\n", controls(4));
    printf("%d %d\n", blocks(1), blocks(2));
    return 0;
}
