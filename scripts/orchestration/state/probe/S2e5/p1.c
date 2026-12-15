/* Row 2/4/13/14 probe: volatile, const, float locals in nested blocks and for-inits */
#include <stdio.h>
int k = 7;
volatile int vg = 1;
float fg = 1.5f;
enum { E1 = 2 };

int f1(int n)
{
    int s = 0;
    for (volatile int i = 0; i < n; ++i)
        s += i + k;
    return s;
}

int f2(void)
{
    int r = 0;
    {
        const int k = 3;
        r += k + 1;
        {
            volatile int k2 = 5;
            k2 += k;
            r += k2;
        }
    }
    return r + k;
}

int f3(float x)
{
    int r = 0;
    {
        float x = 2.5f;
        x = x * 2;
        r = (int)x;
    }
    for (float y = 0; y < 3; y += 1)
        r += (int)(y + x);
    return r;
}

int f4(void)
{
    int arr[E1 + 1];
    {
        const int n = 2;
        int a2[n + 1];
        a2[0] = 1;
        arr[0] = a2[0] + n;
    }
    switch (arr[0]) {
    case 3: return 30;
    default: return 0;
    }
}

int f5(int n)
{
    int s = 0;
    {
        volatile int k = 4;
        for (volatile int i = 0; i < n; ++i) {
            volatile int k = i;
            s += k;
        }
        s += k;
    }
    return s + k;
}

int f6(void)
{
    {
        const int c = 9;
        const int d = c + 1;
        return d + c;
    }
}

int main(void)
{
    printf("%d %d %d %d %d %d\n", f1(5), f2(), f3(1.0f), f4(), f5(4), f6());
    return 0;
}
