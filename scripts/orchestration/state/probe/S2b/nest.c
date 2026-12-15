#include <stdio.h>

static int g;

static int f(int n)
{
    int total = 0;
    static int top_static = 1;
    int i;

    for (i = 0; i < n; ++i) {
        int x = i;
        static int s1 = 3;
        int w = i + 2;
        {
            int x = i + 1;
            static int s1 = 4;
            total += x + s1;
        }
        for (int j = 0; j < 2; ++j) {
            int x = j;
            total += x + s1;
        }
        total += x + w;
    }
    switch (n) {
    case 1: {
        int y = 5;
        static int sy = 6;
        total += y + sy;
        break;
    }
    case 2:
        {
            int y = 7, z = 8, *p = &y;
            total += *p + z;
        }
        break;
    default:
        for (int a = 0, b = 10; a < b; a += 3) {
            int a2 = a * 2;
            total += a2 + b;
        }
        break;
    }
    for (int k = 0; k < 2; ++k)
        total += k;
    for (;;) {
        int q = 1;
        total += q;
        break;
    }
    {
        int x = 3, arr[4], (*pa)[4] = &arr, (*fp)(int) = 0;
        static char sc[3], *sp = 0;
        arr[0] = x;
        total += (*pa)[0] + sc[0] + (sp == 0) + (fp == 0);
    }
    top_static += total;
    return total + top_static;
}

int main(void)
{
    int n;
    static int ms = 9;

    for (n = 0; n < 3; ++n) {
        int v = f(n);
        printf("%d %d\n", n, v);
        {
            int v = ms;
            static int ms2;
            ms2 += v;
            g += ms2;
        }
    }
    printf("%d\n", g);
    return 0;
}
