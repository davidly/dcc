#include <stdio.h>
/* S3p5ax285: a write hidden in a comma expression is not seen by the
   narrowing proof of the array eb itself.
   Wrong on parent and fix: f1 prints 45, expected 301. */
int f1(int n)
{
    int eb[3];
    int k;

    (void)(k = n, eb[1] = 300 + k);
    return eb[1];
}
int f2(int n)
{
    int eb[3];

    eb[1] = 300 + n;
    return eb[1];
}
int main(void)
{
    printf("%d %d\n", f1(1), f2(1));
    return 0;
}
