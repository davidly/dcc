#include <stdio.h>

/* unique field names, local anonymous struct in a nested block, first function of the file */
int f(int k)
{
    int t = 0;
    {
        struct { int zq1; int zq2; } s;
        s.zq1 = k;
        s.zq2 = 2;
        t += s.zq1 + s.zq2;
    }
    return t;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
