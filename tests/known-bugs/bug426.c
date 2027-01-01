/* BUG-426: dccpeep drops a constant that is read only where its test jumps to. */
#include <stdint.h>
#include <stdio.h>

static inline uint8_t f(_Bool p, uint8_t q)
{
    if (p == 200)
        return q;
    if ((int16_t)q != 0)
        return p;
    return q;
}

int main(void)
{
    uint8_t b = 250;
    uint32_t n = 100000;
    int32_t e = -70000;
    _Bool g = 1;

    printf("%ld\n", (long)(int32_t)f(n, b));
    { uint8_t z = f((int8_t)e, g); printf("%d\n", (int)z); }
    return 0;
}
