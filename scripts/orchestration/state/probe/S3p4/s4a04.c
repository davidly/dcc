#include <stdio.h>
/* callee global captured by a caller static local and by a nested-block local */
int cnt = 1000;
static inline int bump(int d)
{
    return cnt + d;
}
int run(int n)
{
    static int cnt = 7;
    int r = bump(n);
    {
        int cnt = 20;
        r += bump(cnt);
        {
            int cnt = 300;
            r += bump(1);
        }
    }
    return r + cnt;
}
int main(void)
{
    printf("%d\n", run(2));
    return 0;
}
