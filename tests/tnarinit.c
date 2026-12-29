/* BUG-374: an int is not narrowed to a byte when it takes the value of a name
 * that an initializer or an enumerator outside the analysed text set. */
#include <stdint.h>
#include <stdio.h>
int16_t buf[3] = { 300, 301, 302 };
static int plain(void)
{
    int e = 700, small = 7;
    register int r, s;

    r = e;
    s = small;
    return r + s;
}
static int constant(void)
{
    const int e = 701;
    enum { K = 702, L = 3 };
    int a[4];

    a[0] = e;
    a[1] = K;
    a[2] = L;
    return a[0] - a[1] + a[2] * 1000;
}
static int element(int n)
{
    int sum = 0;
    int16_t *p = buf;

    for (; n > 0; n--) {
        int a[4];
        register int r;

        r = p[1];
        a[1] = p[2];
        sum += r + a[1];
    }
    return sum;
}
static int inner(void)
{
    int a[4];
    register int r, q;

    {
        static int16_t t[2] = { 703, 704 };
        int e = 705;

        r = t[1];
        a[2] = e;
    }
    for (int i = 706; i < 707; i++)
        q = i;
    return r + a[2] - q;
}
int main(void)
{
    printf("%d %d %d %d\n", plain(), constant(), element(2), inner());
    return 0;
}
