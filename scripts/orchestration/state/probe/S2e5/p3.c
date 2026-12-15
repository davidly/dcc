/* Row 2/10: hidden-symbol interactions; same-name hiding in both directions; goto spans */
#include <stdio.h>
volatile int v = 3;
const int c0 = 4;
float f0 = 1.0f;

int h1(int n)
{
    int s = v;
    {
        volatile int v = 5;
        s += v;
        {
            int v = 6;
            s += v;
        }
        s += v;
    }
    {
        const int c0 = 8;
        s += c0;
        {
            volatile int c0 = 9;
            s += c0;
        }
    }
    for (int i = 0; i < n; ++i) {
        float f0 = i;
        s += (int)f0;
    }
    return s + v + c0 + (int)f0;
}

int h2(int n)
{
    int s = 0;
    {
        volatile int a = 1;
        if (n) goto out;
        s += a;
    }
    {
        const int a = 2;
        s += a;
    }
out:
    {
        float a = 3.0f;
        s += (int)a;
    }
    return s;
}

int main(void)
{
    printf("%d %d\n", h1(3), h2(1));
    return 0;
}
