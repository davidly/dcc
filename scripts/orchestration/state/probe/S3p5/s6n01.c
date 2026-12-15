#include <stdio.h>

/* static dependency written only AFTER the window, read on the next call */
int st1(int n)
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

/* write before the window only through a loop-carried path with goto */
int gt1(int n)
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

int main(void)
{
    int x;

    x = st1(300);
    x = st1(5);
    printf("%d\n", x);
    printf("%d\n", gt1(300));
    return 0;
}
