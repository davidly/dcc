#include <stdio.h>
/* S3p5ax282: a const-folded dependency (enum constant, const int, an
   initialised never-modified int) is trusted by narrow_dep_has_unseen_write
   although its value is wide. Wrong on parent and fix: g2..g5 print 44,
   expected 300 (g5: 301). Only the literal form g1 is handled. */
enum { K = 300 };
int g1(void)
{
    int a[10];

    a[0] = 300;
    return a[0];
}
int g2(void)
{
    int a[10];

    a[0] = K;
    return a[0];
}
int g3(void)
{
    const int e = 300;
    int a[10];

    a[0] = e;
    return a[0];
}
int g4(void)
{
    int e = 300;
    int a[10];

    a[0] = e;
    return a[0];
}
int g5(void)
{
    int e = 300;
    int a[10];

    a[0] = e;
    a[1] = 1;
    return a[0] + a[1];
}
int main(void)
{
    printf("%d %d %d %d %d\n", g1(), g2(), g3(), g4(), g5());
    return 0;
}
