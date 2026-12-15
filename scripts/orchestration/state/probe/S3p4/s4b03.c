#include <stdio.h>
/* caller local shadowing in nested blocks entered twice; global declared after a local of that name */
int w = 6;
static inline int addw(int x) { return x + w; }
int loop(int n)
{
    int i;
    int r = 0;
    for (i = 0; i < 2; i++) {
        int w = 20 + i;
        r += addw(i);
        {
            int w = 300;
            r += addw(w - 299) + w;
        }
        r += w;
    }
    return r + n;
}
int early(int n)
{
    int v = 1;
    {
        int v2 = 2;
        v += v2;
    }
    return v + n;
}
int vv = 70;
static inline int addv(int x) { return x + vv; }
int late(int n)
{
    int vv = 5;
    return addv(n) + vv;
}
int sw(int n)
{
    int r = 0;
    switch (n) {
    case 1: {
        int w = 9;
        r = addw(w);
        break;
    }
    default:
        r = addw(n);
    }
    return r;
}
int main(void)
{
    printf("%d %d %d %d %d\n", loop(1), early(2), late(3), sw(1), sw(2));
    return 0;
}
