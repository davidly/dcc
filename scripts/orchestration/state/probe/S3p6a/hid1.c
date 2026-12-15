#include <stdio.h>

static int gv[3] = { 10, 20, 30 };
static int gi = 1;

static int h1(int *p, int i)
{
    int s = 0;
    {
        s += p[i];
        int i = 2;
        s += p[i];
    }
    return s;
}

static int h2(void)
{
    int a[4] = { 1, 2, 3, 4 };
    int s = 0;
    {
        s += a[2];
        s += (int)sizeof(a) / (int)sizeof(a[0]);
        int *a = &s;
        s += (a != 0);
    }
    return s;
}

static int h3(void)
{
    int s = 0;
    {
        s += gv[gi];
        int gi = 2;
        s += gv[gi];
    }
    return s;
}

static int h4(unsigned u)
{
    long r = 0;
    {
        r += (long)(u << 1);
        long u = 70000L;
        r += u << 1;
    }
    return (int)(r & 0x7fff);
}

static int h5(char c)
{
    int r = c;
    {
        r += sizeof(c);
        int c = 1;
        r += (int)sizeof(c) * 0;
    }
    return r;
}

static int h6(int n)
{
    int s = 0;
    {
        int i;
        for (i = 0; i < n; i++)
            s += gv[i % 3];
        {
            unsigned i = 1;
            s += (int)(i << 2);
        }
    }
    return s;
}

int main(void)
{
    int a[3] = { 1, 2, 3 };

    printf("%d %d %d %d %d %d\n", h1(a, 0), h2(), h3(), h4(3), h5(2), h6(5));
    return 0;
}
