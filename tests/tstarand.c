/*
 * tstarand.c - regression test for `*&x`: the AST builder reads it as `x`
 * (C11 6.5.3.2p3: neither operator is evaluated, the result is x itself), so
 * the pair neither takes x's address nor keeps x in memory. Covers reads,
 * writes, ++/--, compound assignment, sizeof and `&*&x` on every scalar type,
 * for locals, parameters, globals, statics, for-init locals, nested-block
 * locals and volatile objects, plus objects whose address really escapes
 * elsewhere. Expected output comes from the host compiler.
 */
#include <stdio.h>
#include <stdint.h>

static int32_t g32 = 100000L;
static uint16_t gu16 = 40000u;
static int8_t gs8 = -5;
static int16_t gcount;

struct Pair {
    int16_t a;
    int16_t b;
};

static int16_t table[4] = { 3, 5, 7, 9 };

static int16_t param_forms(int16_t a, uint8_t b, int32_t c)
{
    *&a += (int16_t)(*&b);
    (*&b)++;
    *&c = *&c * 3 + (*&a);
    return (int16_t)((*&a) + (*&b) + (int16_t)(*&c));
}

static int32_t narrow_wide(void)
{
    int8_t s8 = -7;
    uint8_t u8 = 250;
    int16_t s16 = -300;
    uint16_t u16 = 65000u;
    int32_t s32 = -70000L;
    uint32_t u32 = 4000000000UL;
    int32_t sum = 0;

    sum += *&s8;
    sum += *&u8;
    sum += *&s16;
    sum += *&u16;
    sum += *&s32;
    sum += (int32_t)(*&u32 >> 8);
    *&s8 = (int8_t)(*&s8 - 100);
    *&u8 = (uint8_t)(*&u8 + 10);
    *&u16 += 600;
    (*&s32)--;
    ++(*&s16);
    sum += *&s8 + *&u8 + *&s16 + (int32_t)*&u16 + *&s32;
    return sum;
}

static int16_t compare_forms(void)
{
    uint32_t b10 = (int32_t)-41;
    int16_t r = 0;

    if (1 > (*&b10))
        r += 1;
    if ((*&b10) > 1)
        r += 2;
    if (!(*&b10))
        r += 4;
    return r;
}

static int16_t pointer_forms(void)
{
    int16_t v = 11;
    int16_t w = 22;
    int16_t *p = &v;
    int16_t **pp = &p;
    int16_t sum = 0;
    struct Pair pair = { 4, 6 };
    struct Pair *sp = &pair;

    sum += *(*&p);
    *(*&p) = 12;
    (*(*&p))++;
    sum += v;
    *&p = &w;
    sum += *p;
    sum += (*&p)[0];
    sum += (*&sp)->a + (*&sp)->b;
    (*&sp)->b = 9;
    sum += pair.b;
    sum += **pp;
    sum += (int16_t)(&*&v == &v);
    sum += (int16_t)(*&*&w);
    sum += (*&table)[2];
    return sum;
}

static int16_t escape_forms(void)
{
    int16_t x = 1;
    int16_t *alias = &x;
    int16_t r = 0;

    *&x = 7;
    r += *alias;
    *alias = 9;
    r += *&x;
    (*&x) += 3;
    r += *alias;
    return r;
}

static int16_t scope_forms(void)
{
    int16_t acc = 0;
    int16_t i;

    for (i = 0; i < 3; i++) {
        int16_t inner = (int16_t)(i * 10);
        {
            int16_t deeper = (int16_t)(inner + 1);

            acc += *&deeper;
            (*&deeper) += 5;
            acc += deeper;
        }
        acc += *&inner;
    }
    for (int16_t k = 0; (*&k) < 4; (*&k)++)
        acc += *&k;
    return acc;
}

static int32_t global_forms(void)
{
    static uint8_t s_byte = 200;
    int32_t r = 0;

    r += *&g32;
    *&g32 += 5;
    r += *&g32;
    r += *&gu16;
    (*&gu16)++;
    r += *&gu16;
    r += *&gs8;
    *&gs8 = (int8_t)(*&gs8 * 3);
    r += gs8;
    r += *&s_byte;
    (*&s_byte)++;
    r += s_byte;
    (*&gcount)++;
    ++(*&gcount);
    r += gcount;
    return r;
}

static int16_t volatile_forms(void)
{
    volatile int16_t vv = 5;
    int16_t r = 0;

    r += *&vv;
    *&vv = 8;
    (*&vv)++;
    r += vv;
    return r;
}

static int16_t float_forms(void)
{
    float f = 1.5f;
    float h = 2.25f;

    *&f = *&f + 1.0f;
    *&h *= 2.0f;
    return (int16_t)((*&f) * 4.0f + (*&h));
}

int main(void)
{
    printf("param %d\n", (int)param_forms(10, 20, 30L));
    printf("narrow %ld\n", (long)narrow_wide());
    printf("compare %d\n", (int)compare_forms());
    printf("pointer %d\n", (int)pointer_forms());
    printf("escape %d\n", (int)escape_forms());
    printf("scope %d\n", (int)scope_forms());
    printf("global %ld\n", (long)global_forms());
    printf("volatile %d\n", (int)volatile_forms());
    printf("float %d\n", (int)float_forms());
    printf("sizeof %d %d %d %d\n", (int)sizeof(*&g32), (int)sizeof(*&gs8),
           (int)sizeof(&*&gu16) == (int)sizeof(&gu16), (int)sizeof(*&table));
    return 0;
}
