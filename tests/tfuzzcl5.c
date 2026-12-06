/* Regressions from generator block-scope pointers and pointer stepping, all
 * declared in a nested block where lowering cannot yet see the types:
 * 32-bit arithmetic and compound assignment through `**pp`, `pp[0][0]` and
 * `*pp[0]`; `**(*&pp)` and `*((*&q) += n)`; and `&(i)[a]` and `&i[a]`
 * static initializers. */

#include <stdint.h>
#include <stdio.h>

static uint32_t a4[4] = { 257, 0x4bfdecbUL, 0xfffffffdUL, 100 };
static uint32_t *g_reversed[3] = { &(2)[a4], &1[a4], &(1 + 2)[a4] };
static uint32_t *g_sum = &(1 + 1)[a4];
static int16_t h4[4] = { -1, 2, -3, 4 };
static int16_t *g_short = &(3)[h4];

static uint32_t wide_through_pointer_to_pointer(void)
{
    uint32_t r = 0;
    {
        uint32_t *s = &a4[1];
        uint32_t **ss = &s;
        uint32_t x;

        x = **ss + 1;
        r = r * 31 + x;
        x = ss[0][0] + 1;
        r = r * 31 + x;
        x = *ss[0] * 3;
        r = r * 31 + x;
        x = ss[0][1] + ss[0][0];
        r = r * 31 + x;
        **ss -= 21930;
        r = r * 31 + a4[1];
        **ss += 0xffff;
        r = r * 31 + a4[1];
        **ss *= 3;
        r = r * 31 + a4[1];
        *ss[0] -= 21930;
        r = r * 31 + a4[1];
        (*ss)[0] -= 5;
        r = r * 31 + a4[1];
        **ss = **ss - 21930;
        r = r * 31 + a4[1];
    }
    return r;
}

static uint32_t through_address_of_pointer(void)
{
    uint32_t r = 0;
    {
        uint8_t b[6] = { 1, 2, 3, 4, 5, 6 };
        uint8_t *q = b;
        uint8_t *p = &b[1];
        uint8_t **pp = &p;
        uint16_t w[5] = { 10, 20, 30, 40, 50 };
        uint16_t *wq = w;

        r = r * 31 + **(*&pp);
        r = r * 31 + *(*(*&pp));
        r = r * 31 + *((*&q) += 3);
        r = r * 31 + *((*&q) -= 1);
        r = r * 31 + *((*&wq) += 2);
        r = r * 31 + (uint32_t)(q - b);
        r = r * 31 + (uint32_t)(wq - w);
    }
    return r;
}

static uint32_t reversed_initializers(void)
{
    uint32_t r = 0;

    r = r * 31 + *g_reversed[0];
    r = r * 31 + *g_reversed[1];
    r = r * 31 + *g_reversed[2];
    r = r * 31 + *g_sum;
    r = r * 31 + (uint32_t)(int32_t)*g_short;
    r = r * 31 + (uint32_t)(g_reversed[2] - a4);
    return r;
}

int main(void)
{
    printf("%lx\n", (unsigned long)wide_through_pointer_to_pointer());
    printf("%lx\n", (unsigned long)through_address_of_pointer());
    printf("%lx\n", (unsigned long)reversed_initializers());
    return 0;
}
