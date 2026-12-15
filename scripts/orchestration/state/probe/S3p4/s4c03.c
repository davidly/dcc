#include <stdio.h>
int w = 6;
static inline int addw(int x) { return x + w; }
int sw1(int n)
{
    int r = 0;
    {
        int w = 9;
        r = addw(w);
    }
    return r + n;
}
int sw2(int n)
{
    int w = 9;
    return addw(w) + n;
}
int sw3(int n)
{
    int w = 9;
    return addw(w + 0) + n;
}
int main(void)
{
    printf("%d %d %d\n", sw1(0), sw2(0), sw3(0));
    return 0;
}
