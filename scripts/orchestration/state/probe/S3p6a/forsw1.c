#include <stdio.h>
#include <string.h>

extern int ext_v;
int ext_v = 42;

struct P { int a, b; };

static int k1(int n)
{
    int s = 0;
    for (int i = 0; i < n; i++) {
        for (int i = 10; i < 12; i++)
            s += i;
        s += i;
    }
    return s;
}

static int k2(int v)
{
    int r = 0;
    switch (v) {
        int sw;
    case 1:
        sw = 5;
        r = sw;
        break;
    case 2: {
        int sw = 9;
        r = sw;
        break;
    }
    default:
        r = -1;
    }
    return r;
}

static int k3(int v)
{
    int lab = v;
    goto lab;
lab:
    lab += 1;
    return lab;
}

#define DECL(t, n, v) t n = v

static int k4(void)
{
    DECL(int, mm, 3);
    {
        DECL(int, mm, 4);
        mm++;
        return mm;
    }
}

static int k5(void)
{
    extern int ext_v;
    int r = ext_v;
    {
        int ext_v = 1;
        r += ext_v;
    }
    return r;
}

static int k6(int a, int b)
{
    struct P p = { .b = 2, .a = 1 };
    struct P q = (struct P){ a, b };
    int arr[3] = { [2] = 7, [0] = 1 };
    return p.a + p.b * 10 + q.a * 100 + q.b + arr[0] + arr[2];
}

static int k7(void)
{
    char s[8] = "abc";
    const char *t = "xyz";
    int n = (int)strlen(s);
    {
        char s[4] = "q";
        n += (int)strlen(s);
    }
    return n + (int)strlen(t);
}

static int kr(a, b)
    int a;
    char b;
{
    {
        int a = 3;
        b += a;
    }
    return a + b;
}

int main(void)
{
    printf("%d %d %d %d %d\n", k1(3), k2(1), k2(2), k3(4), k4());
    printf("%d %d %d %d\n", k5(), k6(1, 2), k7(), kr(1, 2));
    return 0;
}
