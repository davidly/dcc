/* #pragma stack_check toggles around and inside function bodies */
#include <stdio.h>

#pragma stack_check(on)
static int guarded(int n)
{
    int buf[8];
    int i, s = 0;

    for (i = 0; i < 8; i++)
        buf[i] = n + i;
#pragma stack_check(off)
    for (i = 0; i < 8; i++)
        s += buf[i];
    return s;
}
#pragma stack_check(off)

static int plain(int n)
{
    int buf[4];
    buf[0] = n;
    buf[3] = n + 1;
    return buf[0] + buf[3];
}

#pragma stack_check(on)
static int again(int n)
{
    char b[10];
    b[0] = (char)n;
    return b[0];
}

int main(void)
{
    printf("%d %d %d\n", guarded(1), plain(2), again(3));
    return 0;
}
