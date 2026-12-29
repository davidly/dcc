/* A pointer to bytes plus or minus a 32-bit offset, and a subscript written
 * with the constant first (`2[a]`), have the pointer's type. */
#include <stdint.h>
#include <stdio.h>

static uint8_t gb[8] = { 1, 200, 3, 4, 5, 6, 7, 8 };
static int8_t gs[4] = { -1, -2, -3, -4 };
static int16_t gw[4] = { 100, -200, 300, -400 };
static int32_t gl[3] = { 70000L, -70000L, 5L };

static int32_t next(int32_t *p) { return ++*p; }

int main(void)
{
    uint8_t b[8];
    int16_t w[4];
    uint8_t *p = gb, *q;
    int32_t l = 5, big = 65538L, neg = -2;
    uint32_t u = 3;
    int16_t i;

    for (i = 0; i < 8; i++)
        b[i] = (uint8_t)(250 + i);
    for (i = 0; i < 4; i++)
        w[i] = (int16_t)(i * 1000);
    printf("%d %d %d\n", *(p + (l & 3)), *(b + u), *((l & 3) + gb));
    q = p + l;
    printf("%d %d %d\n", (int)(q - p), *(q - u), *(q + neg));
    *(b + (u & 7)) = 77;
    *(q - (l - 4)) += 3;
    printf("%d %d %d\n", b[3], gb[4], *(gs + (l & 3)));
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    int value = *(p + (next(&l) & 7));
    printf("%d %d\n", value, (int)l);
#else
    printf("%d %d\n", *(p + (next(&l) & 7)), (int)l);
#endif
    printf("%d %d\n", (int)(big >> 16), *(p + (big & 7)));
    printf("%d %d %d %ld\n", 2[w], 1[gb], 3[gs], (long)1[gl]);
    2[w] = -5;
    1[b] += 9;
    ++3[gw];
    printf("%d %d %d\n", w[2], b[1], gw[3]);
    {
        uint8_t nb[4] = { 9, 8, 7, 255 };
        uint8_t *np = nb;

        printf("%d %d %d\n", *(np + (u & 3)), 3[nb], (0[np])++);
        printf("%d %d\n", nb[0], np + u == &nb[3]);
    }
    return 0;
}
