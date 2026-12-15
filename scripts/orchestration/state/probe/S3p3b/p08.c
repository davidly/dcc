/* K&R and varargs functions */
#include <stdio.h>
#include <stdarg.h>

static int kr(a, b, c)
int a;
char b;
long c;
{
    int t = a + b;
    if (c > 3L)
        goto big;
    return t;
big:
    return t + (int)c;
}

static int va(int n, ...)
{
    va_list ap;
    int i, s = 0;

    va_start(ap, n);
    for (i = 0; i < n; i++) {
        int v = va_arg(ap, int);
        if (v < 0)
            goto stop;
        s += v;
    }
stop:
    va_end(ap);
    return s;
}

int main(void)
{
    printf("%d %d\n", kr(1, 2, 5L), va(3, 4, -1, 6));
    return 0;
}
