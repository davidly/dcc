#include <stdio.h>

struct S { int m; int n; };

int fa(struct S *p)
{
    int r = 0;
    {
        int mm = 5;
        r = p->m + p->n + mm;
    }
    return r;
}

int fb(void)
{
    struct S s;
    int r = 0;
    s.m = 3;
    s.n = 4;
    {
        int mm = 5;
        r = s.m + s.n + mm;
        s.m = mm + 1;
        r += s.m;
    }
    return r;
}

int fc(struct S *p)
{
    int r = 0;
    {
        int mm = 7;
        p->m = mm + 1;
        r = p->m;
        p->m += 2;
    }
    return r + p->m;
}

int main(void)
{
    struct S v;
    v.m = 10;
    v.n = 20;
    printf("%d %d %d\n", fa(&v), fb(), fc(&v));
    return 0;
}
