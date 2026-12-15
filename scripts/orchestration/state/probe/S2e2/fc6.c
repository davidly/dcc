#include <stdio.h>

int fa(int k)
{
    int r = 0;
    if (k) {
        struct T { int m; int n; } t;
        int m = k + 1;
        t.m = m * 2;
        t.n = 4;
        r = t.m * 10 + t.n + m;
    }
    return r;
}

int fb(int k)
{
    int r = 0;
    int i;
    for (i = 0; i < 3; ++i) {
        struct T { int m; int n; } t = { 1, 2 };
        struct T *p = &t;
        int m = k + i;
        p->m = m * 2;
        r += p->m + p->n + t.m + m;
    }
    return r;
}

int main(void)
{
    printf("%d %d\n", fa(3), fb(5));
    return 0;
}
