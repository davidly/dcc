/* BUG-392: a pointer that a sum, a cast, a step, a comma or a `?:` yields is a
 * condition like any other, null or with a low byte of zero. */
#include <stdint.h>
#include <stdio.h>

struct node { int count; int32_t *next; };

int32_t cells[4], *list[2] = { cells, 0 };
struct node nodes[2] = { { 1, cells + 1 }, { 2, 0 } };

static int32_t *at(unsigned address)
{
    return (int32_t *)(uintptr_t)address;
}

static int sums(int32_t *p, char *c, int k)
{
    int n = 0;

    if (p + 1)
        n |= 1;
    if (c + k)
        n |= 2;
    if (cells + k)
        n |= 4;
    if (p - k && c - k)
        n |= 8;
    return n;
}

static int casts(int32_t *p, int i)
{
    int n = 0;

    if ((void *)p)
        n |= 1;
    n |= (char *)p && 1 ? 2 : 0;
    n |= (char *)(uintptr_t)i ? 4 : 0;
    if ((void *)list[1] || (char *)nodes[1].next)
        n |= 8;
    return n;
}

static int steps(int32_t *p, int k)
{
    int n = 0;

    while (p++ && n < 3)
        ++n;
    if (--p)
        n += 10;
    if (p -= k)
        n += 20;
    if (!(p += k))
        n += 40;
    for (p = cells + 3; p != cells && (p -= 1);)
        n += 100;
    return n;
}

static int choices(int32_t *p, int32_t *q, int k)
{
    int n = 0;

    if (k ? p : q)
        n |= 1;
    if (k ? q : 0)
        n |= 2;
    if ((++k, cells + k))
        n |= 4;
    do
        n += 8;
    while ((k ? 0 : p) && n < 40);
    return n;
}

int main(void)
{
    printf("%d %d\n", sums(cells + 1, (char *)(cells + 1), 1), sums(at(0x100), (char *)at(0x100), 0));
    printf("%d %d %d\n", casts(cells, 1), casts(at(0x100), 0x100), casts(at(0), 0));
    printf("%d %d\n", steps(cells, 1), steps(at(0x100), 0));
    printf("%d %d %d\n", choices(cells, at(0), 1), choices(at(0), at(0x100), 0), choices(at(0), at(0), 1));
    return 0;
}
