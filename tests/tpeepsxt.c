/* dccpeep: folding the sign extension of a constant word dropped A although a
 * later load had been turned into a copy of it. */
#include <stdio.h>
#include <stdint.h>

static int32_t steps(int16_t k, int32_t v)
{
    int32_t s = 0;
    int32_t u = v / 3;
    int16_t n = 0;

    while ((int32_t)k == -65537L) {
        n++;
        u = u / 2 + 1;
        if (n > 5)
            break;
    }
    s += n;
    while (2147483647L < u) {
        n++;
        u = u / 2 + 1;
        if (n > 5)
            break;
    }
    s += n;
    return s;
}

int main(void)
{
    printf("%ld %ld\n", (long)steps(1, -1L), (long)steps(1, 65535L));
    return 0;
}
