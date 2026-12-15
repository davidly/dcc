#include <stdio.h>
/* S3p5ax283: a register scalar written only inside a do/while body is
   narrowed to an unsigned byte although it receives 300 + n.
   Wrong on parent and fix: prints 45 45, expected 301 301. */
int f1(int n)
{
    int r = 0;
    register int e;

    do { e = 300 + n; } while (n < 0);
    r = e;
    return r;
}
int f2(int n)
{
    int r = 0;
    register int e;

    do { e = 300 + n; } while (0);
    r = e;
    return r;
}
int main(void)
{
    printf("%d %d\n", f1(1), f2(1));
    return 0;
}
