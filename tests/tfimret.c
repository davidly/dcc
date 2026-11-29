/* Oracle seed 477963: convert the float prefix update of an array member
 * to the integer return type. */
#include <stdint.h>
#include <stdio.h>

static struct Sample {
    float values[2];
} samples[2] = { { { 0.0f, 2.25f } }, { { 0.0f, 25.75f } } };

static int16_t increment(int i)
{
    return ++samples[i].values[1];
}

int main(void)
{
    int16_t first = increment(1);
    int16_t second = increment(1);

    printf("%d %d %d\n", first, second, (int)(samples[1].values[1] * 4.0f));
    return 0;
}
