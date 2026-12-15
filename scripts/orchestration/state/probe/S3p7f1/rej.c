#include <stdint.h>

uint32_t add_wide(uint16_t a, uint32_t b)
{
    uint16_t t = a;

    t += 7;
    return (uint32_t)t + b;
}

int16_t signed_wide(int16_t a, int32_t b)
{
    int16_t t = a;

    t -= 7;
    return (int16_t)((int32_t)t * b);
}
