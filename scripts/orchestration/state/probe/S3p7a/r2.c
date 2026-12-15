#include <stdint.h>
#include <stdio.h>

static float result;

int main(void)
{
    { int16_t b = -3; result = b + 1.0f; }
    printf("%d\n", (int)result);
    return 0;
}
