#include <stdio.h>

int g[16];

static int sum(int n)
{
    int t = 0;
    int i;

    for (i = 0; i < n; i++)
        t += g[i];
    return t;
}

static int tab(void)
{
    int a[8];
    int i;

    for (i = 0; i < 8; i++)
        a[i] = i * 3;
    return a[5];
}

int caller1(void)
{
    int i;
    int t = 0;

    for (i = 0; i < 4; i++)
        t += sum(i) + tab();
    return t;
}

int caller2(int i)
{
    int a[4];

    a[0] = sum(i);
    a[1] = tab();
    return a[0] + a[1];
}

int main(void)
{
    int k;

    for (k = 0; k < 16; k++)
        g[k] = k;
    printf("%d %d\n", caller1(), caller2(5));
    return 0;
}
