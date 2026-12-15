#include <stdint.h>
#include <stdio.h>
typedef char t4[2][2][2][2];
typedef char t12[2][2][2][2][2][2][2][2][2][2][2][2];
int main(void)
{
    t4 y[2][2][2][2][2][2][2][2][2];
    static t12 f[2];
    printf("%ld %ld\n", (long)sizeof y, (long)sizeof f);
    return 0;
}
