/* A bit-field on the left of a compound assignment with a float (BUG-363). */
#include <stdio.h>

struct bits {
    unsigned a : 3;
    unsigned b : 9;
    int c : 6;
};

struct bits g;
float h = 7.0f;

static void show(const struct bits *s)
{
    printf("%u %u %d\n", (unsigned)s->a, (unsigned)s->b, (int)s->c);
}

int main(void)
{
    struct bits l;
    struct bits *p = &g;
    int yes = 1;

    l.a = 1;
    l.b = 75;
    l.c = -9;
    l.b += h;
    l.c += h;
    show(&l);
    l.b += yes ? h : 3;
    l.c -= yes ? h : 3;
    show(&l);

    g.a = 5;
    g.b = 300;
    g.c = -20;
    g.b += h;
    g.c *= 0.5f;
    show(&g);
    p->b *= 0.5f;
    p->a -= 1.5f;
    p->c /= 2.0f;
    show(p);
    printf("%u\n", (unsigned)(p->b += 100.0f));
    printf("%d\n", (int)(p->c -= h));
    return 0;
}
