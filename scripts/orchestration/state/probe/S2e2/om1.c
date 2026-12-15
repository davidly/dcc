#include <stdio.h>

int g(int n)
{
    int x = n;
    int s = 0;
    {
        int x = 5;
        int i;
        for (i = 0; i < 3; ++i)
            x = x + i;
        s += x;
    }
    return s + x;
}

int h(int n)
{
    int x = n;
    int s = 0;
    {
        int x = 7;
        while (x < 10)
            x += 2;
        s += x;
    }
    {
        int x = 1;
        do {
            x *= 2;
        } while (x < 9);
        s += x;
    }
    return s + x;
}

int main(void)
{
    printf("%d %d\n", g(4), h(3));
    return 0;
}
