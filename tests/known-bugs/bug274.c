/* BUG-274: dcc keeps the types of 16 parameters, so a call that passes more
 * arguments than that stops with "MIR emission is required". */
#include <stdio.h>

static int f(int a, int b, int c, int d, int e, int g, int h, int i, int j,
             int k, int l, int m, int n, int o, int p, int q, int r)
{
    return a + b + c + d + e + g + h + i + j + k + l + m + n + o + p + q + 2 * r;
}

int main(void)
{
    printf("%d\n", f(1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17));
    return 0;
}
