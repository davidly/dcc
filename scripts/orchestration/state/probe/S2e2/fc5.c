#include <stdio.h>

struct S { int m; int n; };

int fa(int k)
{
    int r = 0;
    if (k) {
        struct S s;
        int m = k + 1;
        s.m = m * 2;
        s.n = 4;
        r = s.m * 10 + s.n + m;
    }
    return r;
}

int fb(int k)
{
    int r = 0;
    int i;
    for (i = 0; i < 3; ++i) {
        struct S s = { 1, 2 };
        struct S *p = &s;
        int m = k + i;
        p->m = m * 2;
        r += p->m + p->n + s.m + m;
    }
    return r;
}

int fc(int k)
{
    int r = 0;
    while (k > 0) {
        struct S s[2];
        int m = k;
        s[1].m = m;
        s[0].m = 5;
        s[1].n = s[0].m + s[1].m;
        r += s[1].n + m;
        --k;
    }
    return r;
}

int main(void)
{
    printf("%d %d %d\n", fa(3), fb(5), fc(6));
    return 0;
}
