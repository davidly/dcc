/* BUG-373: an int array that gets a constant the block declares after it is
 * not narrowed to bytes. */
#include <stdio.h>
enum { K = 3 };
static int top(void)
{
    int a[4], i;
    enum { K = 1000, L = 5 };

    for (i = 0; i < 4; i++)
        a[i] = K;
    return a[2] + L;
}
static int nested(int n)
{
    int sum = 0;
    {
        int b[4];
        register int r;
        enum { K = 700 } e = K;

        r = K;
        for (n = 0; n < 4; n++)
            b[n] = K;
        sum = b[1] + r + e;
    }
    return sum + K;
}
int main(void)
{
    printf("%d %d\n", top(), nested(1));
    return 0;
}
