#include <stdio.h>

struct N { int zq1; long zq2; };

/* local anonymous struct sharing field names with a named struct */
int f(int k)
{
    struct N n;
    int t = 0;
    n.zq1 = k;
    n.zq2 = 3L;
    {
        struct { int zq1; int zq2; } s;
        s.zq1 = k + 1;
        s.zq2 = 2;
        t += s.zq1 + s.zq2 + n.zq1 + (int)n.zq2;
    }
    return t;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
