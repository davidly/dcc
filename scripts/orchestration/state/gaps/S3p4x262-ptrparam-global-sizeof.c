#include <stdio.h>
short w = 7;
short acc = 9;
static inline void c4(short *p)
{
    *p = acc;
}
static inline int c5(int x)
{
    return x + (int)sizeof(w);
}
int f4(int n)
{
    int a;
    {
        short zz = 0;
        c4(&w);
        a = c5(zz);
    }
    return a;
}
int f5(int n)
{
    int a;
    {
        short zz = 0;
        c4(&acc);
        a = c5(zz);
    }
    return a;
}
int f6(int n)
{
    int a;
    {
        short zz = 0;
        a = c5(zz);
    }
    return a;
}
int f7(int n)
{
    int a;
    {
        short zz = 0;
        c4(&zz);
        a = c5(zz);
    }
    return a;
}
int main(void)
{
    printf("%d\n", f4(5));
    printf("%d\n", f5(5));
    printf("%d\n", f6(5));
    printf("%d\n", f7(5));
}
