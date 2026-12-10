#include <stdio.h>

/* BUG-270: an int array is stored as bytes when every value written to it is
 * provably 0..255, which the compiler proves from the writes inside the
 * block that follows its declaration. A local copied into the array
 * (`a[0] = e;`) was trusted when it had no initializer, although it could
 * have been assigned a wide value BEFORE that block (`e = 300;`), which the
 * forward scan never sees. Every function stores such a value and reads it
 * back, so a byte-wide array would truncate it. */

#define SETE (e = 300 + n)

static void setit(int *p, int v)
{
    *p = v;
}

int w01(int n)
{
    int e;

    e = 300 + n;
    int a[10];

    a[0] = e;
    a[1] = 7;
    return a[0] + a[1];
}

int w02(int n)
{
    int e;

    e = 300 + n;
    {
        int a[10];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int w03(int n)
{
    int e;

    e = n * 100;
    if (n > 0) {
        int a[4];

        a[0] = e;
        a[1] = 1;
        return a[0] + a[1];
    }
    return 0;
}

int w04(int n)
{
    int e, i;

    e = 1;
    for (i = 0; i < 1; i++)
        e = 300 + n;
    {
        int a[8];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int w05(int n)
{
    int e;

    e = 0;
    while (e < 300 + n)
        e += 100;
    {
        int a[8];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int w06(int n)
{
    int e;

    switch (n) {
    case 0:
        e = 300;
        break;
    default:
        e = 301;
        break;
    }
    {
        int a[8];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int w07(int n)
{
    int e;

    e = n ? 300 : 400;
    {
        int a[8];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int w08(int n)
{
    int e;

    e = n;
    e += 300;
    {
        int a[8];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int w09(int n)
{
    int e;

    e = 299 + n;
    e++;
    {
        int a[8];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int w10(int n)
{
    int e;
    int *p;

    p = &e;
    *p = 300 + n;
    {
        int a[8];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int w11(int n)
{
    int e;

    setit(&e, 300 + n);
    {
        int a[8];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int w12(int n)
{
    int e;

    SETE;
    {
        int a[8];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int w13(int n)
{
    int b[4];

    b[0] = 300 + n;
    {
        int a[8];

        a[0] = b[0];
        a[1] = 7;
        return a[0] + a[1];
    }
}

int w14(int n)
{
    int e, f;

    e = 300 + n;
    {
        int a[8];

        f = e;
        a[0] = f;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int w15(int n)
{
    int e;

    e = 300 + n;
    {
        register int r;

        r = e;
        return r + 1;
    }
}

int w16(int n)
{
    int e;

    {
        e = 300 + n;
    }
    {
        int a[8];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int main(void)
{
    printf("%d %d %d %d\n", w01(1), w02(1), w03(3), w04(1));
    printf("%d %d %d %d\n", w05(1), w06(0), w07(1), w08(1));
    printf("%d %d %d %d\n", w09(1), w10(1), w11(1), w12(1));
    printf("%d %d %d %d\n", w13(1), w14(1), w15(1), w16(1));
    return 0;
}
