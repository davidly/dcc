#include <stdio.h>

static struct { int zq1; int zq2; } g = { 7, 8 };

/* local anonymous struct sharing field names with a file-scope anonymous struct */
int f(int k)
{
    int t = g.zq1 + g.zq2;
    for (struct { int zq1; int lim; } c = { 0, 3 }; c.zq1 < c.lim; c.zq1++)
        t += c.zq1 + k;
    return t;
}

int main(void)
{
    printf("%d\n", f(5));
    return 0;
}
