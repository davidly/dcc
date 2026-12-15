#include <stdio.h>
/* no inline functions at all */
int w = 6;
int addw(int x) { return x + w; }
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
    printf("%d %d %d\n", loop(1), sw(1), sw(2));
    return 0;
}
