#include <stdint.h>
#include <stdio.h>

static float result;
static int16_t gb = -3;
static uint8_t gu = 3;

static uint32_t bits(float f)
{
    union { float f; uint32_t u; } value;
    value.f = f;
    return value.u;
}

int main(void)
{
    int16_t lb = -3;
    result = gb + 1.0f;
    printf("global binary %08lx\n", (unsigned long)bits(result));
    result = lb + 1.0f;
    printf("local binary %08lx\n", (unsigned long)bits(result));
    { int16_t b = -3; result = b + 1.0f; }
    printf("block binary %08lx\n", (unsigned long)bits(result));
    result = 1.0f; result += gu;
    printf("global compound %08lx\n", (unsigned long)bits(result));
    { uint8_t b = 3; result = 1.0f; result += b; }
    printf("block compound %08lx\n", (unsigned long)bits(result));
    return 0;
}
