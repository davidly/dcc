#include <stdio.h>

int g = 5;
int h = 100;

static int f1(void)
{
    int a = g;
    int g = 7;
    return a + g;
}

static int f2(int n)
{
    int s = 0;
    int i;
    for (i = 0; i < n; i++) {
        s += h;
        {
            int t = h + 1;
            s += t;
            {
                int h = 3;
                s += h;
            }
        }
    }
    return s;
}

static int f3(int p)
{
    int r = p;
    {
        int p = 9;
        r += p;
    }
    r += p;
    return r;
}

static int f4(void)
{
    char x = 1;
    {
        int y = sizeof(x);
        int x = (int)sizeof(char) + y;
        return x;
    }
}

static int f5(void)
{
    char d = (char)sizeof(d);
    int x = (x = 5, x + 1);
    return d * 10 + x;
}

enum { E1 = 3, E2 };

static int f6(void)
{
    int r = E1;
    {
        enum { E1 = 10 };
        r += E1;
    }
    {
        int E2 = 20;
        r += E2;
    }
    r += E2;
    return r;
}

typedef int T;

static int f7(void)
{
    T a = 4;
    {
        int T = 6;
        a += T;
    }
    return a;
}

static int f8(void)
{
    static int c = 10;
    int r = c;
    {
        static int c = 20;
        r += c;
        c++;
    }
    c++;
    return r;
}

int main(void)
{
    printf("%d %d %d %d %d %d %d\n", f1(), f2(2), f3(1), f4(), f5(), f6(), f7());
    printf("%d %d\n", f8(), f8());
    return 0;
}
