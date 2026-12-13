#include <stdio.h>
#include <stdint.h>

uint16_t ga[4] = { 1, 2, 3, 4 };
int k = 0;

static uint32_t in1(uint32_t a) { return a * 3U + 1U; }

static uint32_t f2(int c)
{
    uint32_t acc = 93U;
    int16_t b = (int16_t)(c + 1);
    uint16_t *r = ga;
    {
        {
            {
                uint8_t w11 = 0;
                do {
                    w11++;
                    if ((int32_t)(r[c & 3] + (in1(r[c & 3]) != ga[ga[0] & 3])) < (int32_t)k) {
                        k++;
                        b = 2;
                    }
                } while (w11 < 1);
            }
        }
        for (int16_t j = 0; j < 2; j++) {
            enum { b = 21, n = 14 };
            for (unsigned char n = 0; n < 3; n++) {
            }
        }
    }
    return acc ^ (uint32_t)r[1];
}

int main(void)
{
    printf("%lu\n", (unsigned long)f2(3));
    return 0;
}
