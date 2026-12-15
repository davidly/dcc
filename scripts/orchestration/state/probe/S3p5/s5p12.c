#include <stdio.h>

/* dcc narrows a[] to unsigned char although e (assigned 300 BEFORE the narrowing window) flows into it */
int e4(void)
{
    int e;

    e = 300;
    int a[10];

    a[0] = e;
    a[1] = 7;
    return a[0] + a[1];
}

int e1(void)
{
    int e;

    e = 300;
    {
        int a[10];

        a[0] = e;
        a[1] = 7;
        return a[0] + a[1];
    }
}

int e5(int n)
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

int main(void)
{
    printf("%d %d %d\n", e4(), e1(), e5(3));
    return 0;
}
