/* Oracle seed 528923: float assignment also works for integer locals beyond
 * the range of an IX-relative load or store. */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    volatile unsigned char padding[132];
    float value = 12.75f;

    padding[131] = 3;
    {
        uint8_t byte;
        int16_t word;

        byte = value;
        word = -value;
        printf("%u %d %d\n", (unsigned)byte, word, (int)padding[131]);
    }
    return 0;
}
