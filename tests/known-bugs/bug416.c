/* BUG-416: a row of `p[][n]` keeps the length n had at entry. */
#include <stdio.h>
static int first(int n, int p[][n]) { n--; return p[1][0]; }
int main(void)
{
    static int a[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
    printf("%d\n", first(3, a));
    return 0;
}
