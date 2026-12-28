/* Frame members and elements that are stored directly and read through a
 * pointer, a block copy or a later value on the stack. */
#include <stdio.h>
#include <string.h>

struct S { int a; int b; };
struct A { int a; int b[4]; };
static struct A ga;
static int gi = 100;

/* The remainder waits on the stack while a constant is stored. */
static unsigned waiting(unsigned char *p, int n)
{
    struct S s = { 0, 1 };
    unsigned r = 0;

    while (n--)
        r += (unsigned)(*p * 3 + r) % 7 + (s.a = 2, s.b) + s.a;
    return r;
}

/* The constant store must not leave anything on the stack. */
static int balanced(int *p, int n)
{
    struct S s = { 0, 1 };
    int r = 0;

    while (n--) {
        s.b = *p;
        s.a = 2;
        r = s.a + s.b;
    }
    return r;
}

/* The copy reads s.a = n. */
static int copied(struct A *q, int n)
{
    struct A s = { 0, { 1, 2, 3, 4 } };
    struct A *p = &s;

    if (n > 5)
        p = &ga;
    s.a = n;
    *q = *p;
    s.a = 2;
    return q->a * 10 + s.a + p->a;
}

/* The address is taken below the store it reads in the next turn. */
static int later_member(int n)
{
    struct S s = { 0, 0 };
    int *p = &gi;
    int i, r = 0;

    for (i = 0; i < n; i++) {
        s.a = i + 5;
        r += *p;
        s.a = 0;
        p = &s.a;
    }
    return r + s.a;
}

static int later_scalar(int n)
{
    int v = 0, i, r = 0;
    int *p = &gi;

    for (i = 0; i < n; i++) {
        v = i + 5;
        r += *p;
        v = 0;
        p = &v;
    }
    return r + v;
}

/* A pointer reaches the elements below the one it was made from. */
static int below(int k)
{
    int a[4];
    int *p = &a[2];
    int r;

    if (k > 3)
        p = &a[3];
    a[1] = k;
    a[2] = 7;
    a[3] = 6;
    r = p[-1];
    a[1] = 9;
    a[2] = 8;
    return r * 100 + a[1] + p[0];
}

static int volatile_member(int n)
{
    volatile struct S s;
    volatile unsigned char b[3];

    s.a = 1;
    s.a = n;
    b[1] = n;
    b[1] |= 0x10;
    s.b = s.a + b[1];
    return s.b;
}

int main(void)
{
    unsigned char o = 3;
    int v = 3, i, r = 0;
    struct A t;

    printf("%u %u\n", waiting(&o, 1), waiting(&o, 3));
    for (i = 0; i < 3; i++)
        r += balanced(&v, 20000);
    printf("%d\n", r);
    printf("%d %d\n", copied(&t, 3), copied(&t, 6));
    printf("%d %d\n", later_member(4), later_scalar(4));
    printf("%d %d\n", below(3), below(4));
    printf("%d\n", volatile_member(5));
    return 0;
}
