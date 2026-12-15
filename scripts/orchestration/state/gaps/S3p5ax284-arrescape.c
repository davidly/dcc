#include <stdio.h>
/* S3p5ax284: eb[] is narrowed although its address escapes through
   `int *p = &eb[1]` declared in a nested block and written via *p.
   Wrong on parent and fix: f1 prints 45, expected 301. */
int f1(int n)
{
    int r = 0;
    int eb[3];

    { int *p = &eb[1]; *p = 300 + n; }
    r = eb[1];
    return r;
}
int f2(int n)
{
    int r = 0;
    int eb[3];

    eb[1] = 300 + n;
    r = eb[1];
    return r;
}
int main(void)
{
    printf("%d %d\n", f1(1), f2(1));
    return 0;
}
