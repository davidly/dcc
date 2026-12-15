#include <stdio.h>
long r;

long shift_long_count(unsigned a, long b)
{
    unsigned ka = a; long kb = b; return (long)(ka << kb);
}

int main(void)
{
    r = shift_long_count(65436U, 3L);
    printf("%lx\n", r);
    return 0;
}
