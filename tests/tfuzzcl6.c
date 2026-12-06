/* Regressions from clang-oracle seeds 20181-26432: a used ++/-- and a 32-bit
 * read, update, division or comparison through a nested-block pointer, a
 * comparison or arithmetic on a 32-bit member read through a block-local
 * struct pointer, and an element of a local reached by `index + &local`. */

#include <stdint.h>
#include <stdio.h>

struct S0 {
    uint16_t m0;
    int32_t m1;
};
struct S2 {
    uint16_t m0;
    int32_t m3;
};
struct S3 {
    uint8_t m0;
    struct S2 m3;
};
union U0 {
    uint8_t m0;
    uint32_t m1;
};

static uint32_t g32[4] = { 0xfffe0001UL, 0x00010000UL, 7, 0x80000000UL };
static struct S3 gs3;
static uint32_t ga4[8] = { 0xff00ff, 0xfffffffeUL, 0xffffff37UL, 0x6551ce2eUL, 7, 16, 0x5c975e15UL, 2 };
static int32_t ga3[3] = { 4, 0x10001L, 6 };

static uint32_t used_step_narrow(void)
{
    uint32_t r = 0;
    {
        uint8_t v = 0;
        uint8_t *p = &v;
        r += --(*p);
        r += ++(*p);
        r += (*p)--;
    }
    {
        uint16_t v = 0;
        uint16_t *p = &v;
        r += --(*p);
        r += ++(*p);
        r += --(*p);
    }
    {
        int8_t v = 127;
        int8_t *p = &v;
        r += (uint32_t)++(*p);
    }
    return r;
}

static uint32_t used_step_bool(void)
{
    uint32_t r = 0;
    {
        _Bool v = 1;
        _Bool *p = &v;
        r += ++(*p);
        r += v;
        r += --(*p);
        r += --(*p);
    }
    return r;
}

static uint32_t step_wide_pointer_chain(void)
{
    uint32_t r = 0;
    {
        uint32_t *p = &g32[0];
        uint32_t **pp = &p;
        r += ++(**pp);
        r += (**pp)--;
        r += --(**pp);
        (**pp)++;
        r += **pp;
    }
    {
        uint32_t *p = &g32[1];
        uint32_t **pp = &p;
        r += --(*(*pp));
        r += (*(*pp))++;
        r += *p;
    }
    return r;
}

static uint32_t divide_wide_pointer_chain(void)
{
    uint32_t r = 0;
    {
        uint32_t *p = &g32[3];
        uint32_t **pp = &p;
        **pp /= 3;
        r += **pp;
        **pp %= 0x1000;
        r += **pp;
        **pp = 0xfffe0000UL;
        **pp /= 2;
        r += **pp;
    }
    return r;
}

static uint32_t compare_wide_pointer_chain(void)
{
    uint32_t r = 0;
    {
        uint32_t *p = &g32[1];
        uint32_t **pp = &p;
        r += (1 >= **pp);
        r += (**pp > 1) * 2;
        r += (**pp > 0xffff) * 4;
        r += (**pp <= 0x10000) * 8;
        r += ((-1) < **pp) * 16;
    }
    return r;
}

static uint32_t compare_wide_member(void)
{
    uint32_t r = 0;
    {
        struct S0 *g8 = &(struct S0){ 0xfffe, 0 };
        g8[0].m1 = 0x8000L;
        r += (1 >= g8[0].m1);
        r += ((1 >= g8[0].m1) & 1) * 2;
        r += (g8[0].m1 - 1 > 0x7fff) * 4;
    }
    return r;
}

static uint32_t compare_shared_member_name(void)
{
    uint32_t r = 0;
    gs3.m3.m3 = 0;
    {
        struct S3 *q = &gs3;
        r += (q->m3.m3 - 5) <= ((uint16_t)1);
        r += ((q->m3.m3 - 5) > ((uint16_t)1)) * 2;
        r += ((q->m3.m3 + 0x10000L) == 0x10000L) * 4;
    }
    gs3.m3.m3 = 0x10000L;
    {
        struct S3 *q = &gs3;
        r += ((q->m3.m3 - 5) <= ((uint16_t)1)) * 8;
        r += ((((uint16_t)0xfedd) < q->m3.m3)) * 16;
    }
    return r;
}

static uint32_t union_member_compare(void)
{
    uint32_t r = 0;
    union U0 t = { 254 };
    int16_t i;
    {
        union U0 *p = &t;
        for (i = 7; i > 3; i -= 1)
            p->m1 += 0xfffffeebUL;
        r += ((uint16_t)0xfedd) > p->m1;
        r += (p->m1 > ((uint16_t)0xfedd)) * 2;
    }
    return r + (uint32_t)(t.m1 & 0xff);
}

static uint32_t bool_xor_wide_step(void)
{
    _Bool l1 = (uint16_t)1;
    {
        int32_t *q = &ga3[0];
        int32_t **s2 = &q;
        l1 ^= (*(++(*s2)));
    }
    return l1;
}

static uint32_t shadowed_pointer_update(void)
{
    uint32_t a4[3] = { 5, 0x10000UL, 9 };
    uint32_t *p4 = &a4[2];
    uint32_t **pp5 = &p4;
    _Bool l1 = (uint16_t)1;
    {
        uint32_t *pp5 = &a4[1];
        uint32_t **sqq7 = &pp5;
        l1 -= (*(pp5 -= '\1'));
        (*(*sqq7)) -= (((int32_t)0) - l1);
    }
    return a4[0] + l1 + (**pp5 & 0xff);
}

static uint32_t byte_of_parameter(x0, x1, x2, x3)
    uint32_t x0;
    unsigned short x1;
    uint16_t x2;
    uint32_t x3;
{
    x0 = ((uint16_t)256);
    return *((uint8_t *)&x0 + (ga4[7] & 3));
}

static unsigned byte_of_parameter_chain(void)
{
    unsigned r = 0;
    uint16_t out[2] = { 0, 0 };
    {
        uint16_t *f4 = &out[1];
        (*f4) = byte_of_parameter(0x7fffffffUL, 1, 1, 12159UL);
    }
    r = out[1];
    ga4[7] = 1;
    {
        uint16_t *f4 = &out[0];
        (*f4) = byte_of_parameter(0x7fffffffUL, 1, 1, 12159UL);
    }
    return r * 10 + out[0];
}

int main(void)
{
    printf("%lx\n", (unsigned long)used_step_narrow());
    printf("%lx\n", (unsigned long)used_step_bool());
    printf("%lx %lx %lx\n", (unsigned long)step_wide_pointer_chain(),
           (unsigned long)g32[0], (unsigned long)g32[1]);
    printf("%lx\n", (unsigned long)divide_wide_pointer_chain());
    printf("%lu\n", (unsigned long)compare_wide_pointer_chain());
    printf("%lu\n", (unsigned long)compare_wide_member());
    printf("%lu\n", (unsigned long)compare_shared_member_name());
    printf("%lu\n", (unsigned long)union_member_compare());
    printf("%lu\n", (unsigned long)bool_xor_wide_step());
    printf("%lx\n", (unsigned long)shadowed_pointer_update());
    printf("%u\n", byte_of_parameter_chain());
    return 0;
}
