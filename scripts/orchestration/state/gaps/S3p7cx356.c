#include <stdio.h>
#include <stdint.h>

static int16_t many(int16_t p0, int16_t p1, int16_t p2, int16_t p3, int16_t p4, int16_t p5, int16_t p6, int16_t p7,
                    int16_t p8, int16_t p9, int16_t p10, int16_t p11, int16_t p12, int16_t p13, int16_t p14,
                    int16_t p15, int16_t p16, int16_t p17)
{
    return (int16_t)(p0 + p16 + p17);
}

int main(void)
{
    printf("%d\n", many(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17));
    return 0;
}
