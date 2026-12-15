#include <stdint.h>
#include <stdio.h>

static float float_pun(float f)
{
    union { float f; uint32_t u; } v;
    v.f = f;
    v.u += 0x00800000UL;
    return v.f;
}

int main(void)
{
    printf("%d\n", (int)float_pun(1.0f));
    return 0;
}
