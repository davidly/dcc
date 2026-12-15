#include <stdio.h>

int sink;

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

int e2(void)
{
    int e;
    register int r;

    e = 300;
    r = e;
    return r;
}

int e3(void)
{
    int e;
    int i;

    e = 300;
    for (i = e; i < 305; i++)
        sink += i;
    return sink;
}

int main(void)
{
    printf("%d %d %d\n", e1(), e2(), e3());
    return 0;
}
