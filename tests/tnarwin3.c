#include <stdio.h>

/* Narrowing controls for BUG-270: both functions keep their narrowed
 * locals (the unit test compares the generated code with -fno-narrow). The
 * dependency of u01 is unsigned-byte typed, so its type bounds every write;
 * i01 has block-local counters and no outside dependency. */

int u01(int n)
{
    unsigned char e;

    e = 200 + n;
    {
        int a[8];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int i01(int n)
{
    int r;

    r = 0;
    {
        int i;
        int a[16];

        for (i = 15; i > 0; --i)
            a[i] = i;
        a[0] = 0;
        for (i = 0; i < 16; i++)
            r += a[i] ^ n;
    }
    return r;
}

int main(void)
{
    printf("%d %d\n", u01(1), i01(3));
    return 0;
}
