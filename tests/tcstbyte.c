/* BUG-378: a constant that is stored to a byte of a local array and read again
 * was taken from a stack slot that nothing writes. */
#include <stdio.h>
static int once(int n)
{
    unsigned char a[3];
again:
    if (--n > 0)
        goto again;
    a[2] = 9;
    return a[2] * 10 + a[2];
}
static int twice(int n)
{
    unsigned char a[3];
again:
    if (--n > 0)
        goto again;
    a[1] = a[2] = 9;
    return a[1] * 10 + a[2];
}
int main(void)
{
    printf("%d %d\n", once(3), twice(3));
    return 0;
}
