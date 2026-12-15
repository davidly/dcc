#include <stdio.h>
int fa(int k)
{
    int r = 0;
    if (k) {
        struct T { int m; int n; } t;
        int m = k + 1;
    }
}
int fb(int k)
{
    int r = 0;
    int i;
    for (i = 0; i < 3; ++i) {
        struct T { int m; int n; } t = { 1, 2 };
        struct T *p = &t;
        int m = k + i;
        r += p->m + p->n + t.m + m;
    }
}
int main(void)
{
}