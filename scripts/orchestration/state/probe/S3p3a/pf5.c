#include <stdio.h>

/* nested anon in anon in nested block, inline callee, K&R definition */
static int inl(int k)
{
    int t = 0;
    {
        struct { struct { int zq1; int zq2; } in; int zq3; } o;
        o.in.zq1 = k;
        o.in.zq2 = 2;
        o.zq3 = 3;
        t += o.in.zq1 + o.in.zq2 + o.zq3;
    }
    return t;
}

int kr(k)
int k;
{
    int t = 0;
    {
        union { int zq4; char zq5; } u;
        u.zq4 = k;
        t += u.zq4 + u.zq5;
    }
    return t;
}

int main(void)
{
    printf("%d %d\n", inl(5), kr(6));
    return 0;
}
