/* A pointer declared in a nested block: its element stride, dereference width
 * and arithmetic come from the block local's own type, beside the same code
 * with the pointer declared at function scope. Every result is a hash or a
 * count, so a wrong stride or width changes the output. */
#include <stdint.h>
#include <stdio.h>

struct Item {
    unsigned short length;
    unsigned short kind;
};

struct Tri {
    uint16_t a;
    uint16_t b;
    uint16_t c;
};

static uint32_t u32[4];
static int32_t s32[4];
static struct Item items[2];
static struct Tri tris[4] = {
    { 1, 2, 3 }, { 4, 5, 6 }, { 7, 8, 9 }, { 10, 11, 12 }
};

static void fill(void)
{
    int i;

    for (i = 0; i < 4; i++) {
        u32[i] = 0xf0f0f0f0UL + i * 0x01020304UL;
        s32[i] = 0x10000L * (i + 1) + i;
    }
}

static uint32_t words_hash(void)
{
    uint32_t h = 0;
    int i;

    for (i = 0; i < 4; i++)
        h = h * 31u + u32[i] + (uint32_t)s32[i];
    return h;
}

static uint32_t blk_words(void)
{
    fill();
    {
        uint32_t *q = u32;
        int32_t *r = s32;
        short v = -3;

        q[0] ^= (unsigned short)1;
        *(q + 2) ^= (unsigned short)1;
        q[3] -= v;
        r[0] ^= v;
        r[2] += *(r + 1);
        *++r = (int32_t)q[1];
    }
    return words_hash();
}

static uint32_t fn_words(void)
{
    uint32_t *q = u32;
    int32_t *r = s32;
    short v = -3;

    fill();
    q[0] ^= (unsigned short)1;
    *(q + 2) ^= (unsigned short)1;
    q[3] -= v;
    r[0] ^= v;
    r[2] += *(r + 1);
    *++r = (int32_t)q[1];
    return words_hash();
}

static int blk_table(struct Item **table)
{
    int index;

    for (index = 0; index < 2; ++index) {
        struct Item *item = table[index];
        if (item)
            table[index] = item + 1;
    }
    return table[1] == &items[1];
}

static int fn_table(struct Item **table)
{
    int index;
    struct Item *item;

    for (index = 0; index < 2; ++index) {
        item = table[index];
        if (item)
            table[index] = item + 1;
    }
    return table[1] == &items[1];
}

static uint32_t blk_bytes(void)
{
    uint32_t r;
    {
        uint8_t v = 5;
        uint8_t *p = &v;
        uint8_t **pp = &p;
        uint32_t x;

        x = (**pp = 0x1ff5);
        r = x;
        x = (**pp += 0x1ff5);
        r = r * 31 + x;
    }
    return r;
}

static uint32_t fn_bytes(void)
{
    uint32_t r;
    uint8_t v = 5;
    uint8_t *p = &v;
    uint8_t **pp = &p;
    uint32_t x;

    x = (**pp = 0x1ff5);
    r = x;
    x = (**pp += 0x1ff5);
    r = r * 31 + x;
    return r;
}

static uint32_t blk_steps(void)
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

static uint32_t fn_steps(void)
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

static uint32_t blk_stride(void)
{
    uint32_t h = 0;

    fill();
    {
        struct Tri *t = tris;
        struct Tri *e = &tris[3];
        uint32_t *w = u32;
        uint16_t *hp = (uint16_t *)u32;
        uint8_t *bp = (uint8_t *)u32;

        h = h * 31u + (uint32_t)(int16_t)(e - t);
        t += 2;
        h = h * 31u + t->b;
        h = h * 31u + (t - 1)->c;
        h = h * 31u + (uint32_t)(int16_t)(e - t);
        h = h * 31u + (uint32_t)(int16_t)((char *)e - (char *)tris);
        t = &tris[1];
        t++;
        h = h * 31u + t->a;
        h = h * 31u + (uint32_t)(t < e);
        h = h * 31u + (uint32_t)(e - 1 == t + 1);
        h = h * 31u + (uint32_t)(int16_t)(w + 3 - w);
        h = h * 31u + *(w + 3) + w[1];
        h = h * 31u + hp[3] + *(hp + 5);
        h = h * 31u + bp[5] + *(bp + 9);
    }
    return h;
}

static uint32_t fn_stride(void)
{
    uint32_t h = 0;
    struct Tri *t = tris;
    struct Tri *e = &tris[3];
    uint32_t *w = u32;
    uint16_t *hp = (uint16_t *)u32;
    uint8_t *bp = (uint8_t *)u32;

    fill();
    h = h * 31u + (uint32_t)(int16_t)(e - t);
    t += 2;
    h = h * 31u + t->b;
    h = h * 31u + (t - 1)->c;
    h = h * 31u + (uint32_t)(int16_t)(e - t);
    h = h * 31u + (uint32_t)(int16_t)((char *)e - (char *)tris);
    t = &tris[1];
    t++;
    h = h * 31u + t->a;
    h = h * 31u + (uint32_t)(t < e);
    h = h * 31u + (uint32_t)(e - 1 == t + 1);
    h = h * 31u + (uint32_t)(int16_t)(w + 3 - w);
    h = h * 31u + *(w + 3) + w[1];
    h = h * 31u + hp[3] + *(hp + 5);
    h = h * 31u + bp[5] + *(bp + 9);
    return h;
}

int main(void)
{
    struct Item *t[2];
    uint32_t x;
    uint32_t y;
    int a;
    int b;

    x = blk_words();
    y = fn_words();
    printf("words %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    t[0] = 0;
    t[1] = &items[0];
    a = blk_table(t);
    t[0] = 0;
    t[1] = &items[0];
    b = fn_table(t);
    printf("table %d %d same=%d\n", a, b, a == b);
    x = blk_bytes();
    y = fn_bytes();
    printf("bytes %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    x = blk_steps();
    y = fn_steps();
    printf("steps %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    x = blk_stride();
    y = fn_stride();
    printf("stride %08lx %08lx same=%d\n", (unsigned long)x, (unsigned long)y, x == y);
    return 0;
}
