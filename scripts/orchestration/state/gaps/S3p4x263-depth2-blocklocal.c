#include <stdio.h>
static short acc = 3;
static short tot = 5;
static short lim = 9;
static short *ptr = &acc;
static inline int c0(int x)
{
    return (int)sizeof("abcd") + x + tot;
}
static inline int c3(int x)
{
    return c0(x + acc);
}
static inline int c4(int x)
{
    short *q = ptr;
    return *q + x + lim;
}
int f6(int n)
{
    int a, b;
    {
        short zz = 7;
        a = c3((zz & 15));
        b = c4(n);
        printf("a=%d b=%d\n", a, b);
    }
    return a;
}
int f7(int n)
{
    int a, b;
    short zz = 7;
    a = c3((zz & 15));
    b = c4(n);
    printf("a=%d b=%d\n", a, b);
    return a;
}
int main(void)
{
    printf("%d\n", f6(7));
    printf("%d\n", f7(7));
}
