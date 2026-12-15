#include <stdio.h>

struct S { int m; int n; };

int fa(struct S *p)
{
    int r = p->m;
    {
        int m = 1;
        p->m = 9 + m;
    }
    return p->m + r;
}

int fb(struct S *p, struct S *q)
{
    int r = q->m;
    {
        int m = 2;
        p->m = 30 + m;
    }
    return q->m * 100 + r;
}

int main(void)
{
    struct S v;
    v.m = 10;
    v.n = 20;
    printf("%d\n", fa(&v));
    v.m = 10;
    printf("%d\n", fb(&v, &v));
    return 0;
}
