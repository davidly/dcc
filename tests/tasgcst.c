/* A read through a cast of an assignment to a pointer (BUG-403). */
#include <stdio.h>
#include <stdint.h>

static int16_t g[3] = { 1, 2, 3 }, *gp;

static int one(int16_t *a)
{
    void *p;

    return *(int16_t *)(p = a) + 1;
}

static int two(int16_t *a, int16_t *b)
{
    void *p, *q;

    return *(int16_t *)(p = a) + *(int16_t *)(q = b);
}

static int again(int16_t *a)
{
    char *p;

    return *(int16_t *)(p = (char *)a) + *(int16_t *)(p + 2) + *a;
}

int main(void)
{
    int16_t v[4] = { 0, 3, 6, 9 }, *p;
    char s[] = "abcd", *c;

    printf("%d\n", *(int16_t *)(p = v + 2));
    printf("%d\n", *(int16_t *)(p -= 1));
    printf("%d\n", *(int16_t *)(++p));
    printf("%d", *(int16_t *)(p += 1));
    printf(" %d\n", p == v + 3);
    printf("%d", *(int16_t *)(gp = g + 1));
    printf(" %d\n", *gp);
    printf("%c", *(char *)(c = s + 2));
    printf(" %c\n", *c);
    *(int16_t *)(p = v) = 8;
    printf("%d %d\n", v[0], *p);
    printf("%d %d %d\n", one(g + 1), two(g + 1, g + 2), again(g));
    return 0;
}
