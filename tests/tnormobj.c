/* A declined rewrite of a function restores its objects too (BUG-364). */
#include <stdio.h>
#include <stdint.h>

static int nested(char *p)
{
    int x = 0;
    if (p != 0) {
        if (p != 0)
            x = 5;
    }
    return x;
}

static uint8_t looped(int16_t a, const uint8_t *p)
{
    uint8_t x = a, n = 3;
    while (n--) {
        if (p != 0) {
            if (p != 0) {
            }
        } else
            x = (uint8_t)255 >> 3;
    }
    return x;
}

static uint16_t constant(uint8_t a, uint8_t c, const uint8_t *p)
{
    uint16_t n;
    for (n = 7; n; --n)
        if ((uint16_t)((uint16_t)c - (uint16_t)a)) {
        }
    if ((int8_t)127 >> 5)
        if (p == 0) {
            if (p != 0) {
            }
        }
    return a + c;
}

int main(void)
{
    uint8_t v = 1;

    printf("%d %d\n", nested(0), nested("a"));
    printf("%d %d\n", (int)looped(7, 0), (int)looped(7, &v));
    printf("%u %u\n", (unsigned)constant(5, 1, 0), (unsigned)constant(5, 1, &v));
    return 0;
}
