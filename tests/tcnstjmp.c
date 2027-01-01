/* A Boolean constant that is read only where its test jumps to (BUG-426). */
#include <stdint.h>
#include <stdio.h>

static inline uint8_t nonzero(_Bool p, uint8_t q)
{
    if (p == 200)
        return q;
    if ((int16_t)q != 0)
        return p;
    return q;
}

static inline uint8_t zero(_Bool p, uint8_t q)
{
    if (p == 200)
        return q;
    if ((int16_t)q == 0)
        return p;
    return q;
}

static inline int negative(_Bool p, int16_t q)
{
    if (p == 200)
        return q;
    if (q < 0)
        return p;
    return q;
}

static void first(void)
{
    uint8_t b = 250;
    uint32_t n = 100000;
    int32_t e = -70000;
    _Bool g = 1;

    printf("%ld\n", (long)(int32_t)nonzero(n, b));
    { uint8_t z = nonzero((int8_t)e, g); printf("%d\n", (int)z); }
}

static void second(void)
{
    uint8_t b = 0;
    uint32_t n = 100000;

    printf("%ld\n", (long)(int32_t)nonzero(n, b));
}

static void third(void)
{
    uint8_t b = 0;
    uint32_t n = 100000;

    printf("%ld\n", (long)(int32_t)zero(n, b));
}

static void fourth(void)
{
    int16_t b = -9;
    uint32_t n = 100000;

    printf("%d\n", (int)negative(n, b));
}

static void fifth(uint8_t b)
{
    uint32_t n = 100000;

    printf("%ld\n", (long)(int32_t)nonzero(n, b));
    printf("%ld\n", (long)(int32_t)zero(n, b));
}

int main(void)
{
    first();
    second();
    third();
    fourth();
    fifth(250);
    fifth(0);
    return 0;
}
