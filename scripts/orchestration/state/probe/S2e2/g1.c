#include <stdio.h>

int f(int k)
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
    printf("%d\n", f(5));
    return 0;
}
