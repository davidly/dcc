#include <stdint.h>
#include <stdio.h>

static uint32_t blk(void)
{
    uint32_t r;
    {
        uint8_t a[4] = { 1, 2, 3, 4 };
        uint8_t *q = a;
        int16_t h[4] = { 1, 2, 3, 4 };
        int16_t *hq = h;
        uint32_t x;

        x = (*q++ = 0x1ff5);
        r = x;
        x = (*++q = 0x2ff6);
        r = r * 31 + x;
        x = (*(1 + q) += 0x1ff5);
        r = r * 31 + x;
        x = (*--q <<= 3);
        r = r * 31 + x;
        x = (uint32_t)(*++hq = 0x1ff5ff);
        r = r * 31 + x;
        x = (uint32_t)(*(hq + 1) -= 0x1ff5ff);
        r = r * 31 + x;
    }
    return r;
}

static uint32_t fn(void)
{
    uint32_t r;
    uint8_t a[4] = { 1, 2, 3, 4 };
    uint8_t *q = a;
    int16_t h[4] = { 1, 2, 3, 4 };
    int16_t *hq = h;
    uint32_t x;

    x = (*q++ = 0x1ff5);
    r = x;
    x = (*++q = 0x2ff6);
    r = r * 31 + x;
    x = (*(1 + q) += 0x1ff5);
    r = r * 31 + x;
    x = (*--q <<= 3);
    r = r * 31 + x;
    x = (uint32_t)(*++hq = 0x1ff5ff);
    r = r * 31 + x;
    x = (uint32_t)(*(hq + 1) -= 0x1ff5ff);
    r = r * 31 + x;
    return r;
}

int main(void)
{
    printf("%lx %lx\n", (unsigned long)blk(), (unsigned long)fn());
    return 0;
}
