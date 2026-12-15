/* recursion, register and narrowing candidates (byte arrays, counting loops) */
#include <stdio.h>

static int fib(int n)
{
    return n < 2 ? n : fib(n - 1) + fib(n - 2);
}

static int narrow(int n)
{
    int tab[16];
    register int i;
    unsigned char c;
    int s = 0;

    for (i = 0; i < 16; i++)
        tab[i] = (i * 5) & 0x7f;
    for (c = 0; c < 10; c++)
        s += tab[c] + c;
    {
        int hist[8];
        int j;
        for (j = 0; j < 8; j++)
            hist[j] = j;
        for (j = 0; j < n && j < 8; j++)
            s += hist[j];
    }
    return s + fib(n);
}

int main(void)
{
    printf("%d\n", narrow(6));
    return 0;
}
