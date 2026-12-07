/* Check integer/float conversions after deferred typing and in constant folding. */
#include <stdint.h>
#include <stdio.h>

static uint32_t u = 3;
static int32_t s = 10;
static int32_t taken;

static void update(void)
{
    {
        volatile float factor = 1.5f;
        (*&u) *= factor;
    }
    {
        float step = 1.5f;
        (*&s) -= ++step;
    }
}

static void fold(void)
{
    const int16_t neg = -1;
    const int32_t wide = -123456L;
    const uint32_t high = 0xffffffffUL;

    (-(neg * (-468.038f)) < 32767.0f) ? 1.0f : (taken = 1);
    printf("%ld %ld %d\n", (long)taken, (long)(wide * 0.5f),
           (int)(high * 0.5f > 1.0f));
}

int main(void)
{
    update();
    printf("%lu %ld\n", (unsigned long)u, (long)s);
    fold();
    return 0;
}
