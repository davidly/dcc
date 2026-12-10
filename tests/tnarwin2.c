#include <stdio.h>

/* BUG-270/271: the narrowing scan of a block also cannot see a write to a
 * trusted local that lies AFTER the block but runs before it: inside an
 * enclosing loop (the read is guarded on the first pass), through a goto, or
 * for a static that keeps the value of the previous call. */

#define SETE (e = 300 + n + i)

int l01(int n)
{
    int e, i, r;

    r = 0;
    for (i = 0; i < 3; i++) {
        {
            int a[8];

            if (i > 0)
                a[0] = e;
            else
                a[0] = 0;
            a[1] = 7;
            r += a[0] + a[1];
        }
        e = 300 + n + i;
    }
    return r;
}

int l02(int n)
{
    int e, i, r;

    r = 0;
    i = 0;
    while (i < 3) {
        if (i > 0) {
            int a[8];

            a[0] = e;
            a[1] = 7;
            r += a[0] + a[1];
        }
        e = 300 + n + i;
        i++;
    }
    return r;
}

int l03(int n)
{
    int e, i, r;

    r = 0;
    i = 0;
    do {
        if (i > 0) {
            int a[8];

            a[0] = e;
            a[1] = 7;
            r += a[0] + a[1];
        }
        e = 300 + n + i;
        i++;
    } while (i < 3);
    return r;
}

int l04(int n)
{
    int e, i, r;

    r = 0;
    for (i = 0; i < 3; i++) {
        {
            int a[8];

            if (i > 0)
                a[0] = e;
            else
                a[0] = 0;
            a[1] = 7;
            r += a[0] + a[1];
        }
        SETE;
    }
    return r;
}

int g01(int n)
{
    int e;
    int r = 0;
    int pass = 0;

again:
    if (pass == 1)
        goto use;
    pass = 1;
    goto set;
use:
    {
        int a[4];

        a[0] = e;
        a[1] = 1;
        r = a[0] + a[1];
    }
    return r;
set:
    e = n;
    goto again;
}

int s01(int n)
{
    static int e;
    int r;

    {
        int a[4];

        a[0] = e;
        a[1] = 1;
        r = a[0] + a[1];
    }
    e = n;
    return r;
}

int s02(int n)
{
    static int e = 300;
    int a[4];

    a[0] = e;
    a[1] = 1;
    return a[0] + a[1] + n - n;
}

int s03(int n)
{
    static int e;
    int a[4];

    a[0] = e;
    a[1] = 1;
    e = n;
    return a[0] + a[1];
}

int k01(n)
int n;
{
    int e;

    e = n * 3;
    {
        int a[8];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int c01(int n)
{
    int e;

    e = 300 + n;
    switch (n) {
    case 0: {
        int a[8];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
    default:
        return 0;
    }
}

int main(void)
{
    int x;

    printf("%d %d %d %d\n", l01(1), l02(1), l03(1), l04(1));
    printf("%d\n", g01(300));
    x = s01(300);
    printf("%d %d\n", x, s01(5));
    printf("%d\n", s02(0));
    x = s03(300);
    printf("%d %d\n", x, s03(5));
    printf("%d %d\n", k01(100), c01(0));
    return 0;
}
