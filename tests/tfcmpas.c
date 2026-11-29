/* Oracle seed 474334: a compound assignment uses the float type of a
 * block-local assignment even when that value is negated. */
#include <stdint.h>
#include <stdio.h>

static int16_t result = 17828;

static void scale(float factor)
{
    {
        float local = 1.0f;
        result *= -(local = factor);
    }
}

int main(void)
{
    scale(0.5f);
    printf("%d\n", result);
    return 0;
}
