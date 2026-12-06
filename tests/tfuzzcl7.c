/* Regressions from clang-oracle seeds 27006-43667: operations on locals of
 * nested blocks and for-init variables, whose types are only resolved after
 * lowering. They cover an address-taken wide ++ whose fused update was
 * reordered past a store through the address, a deferred ?: used as a
 * comparison operand, a wide operand of % in a variadic call, an unsigned
 * comparison through (&x)->m, an unresolved identifier as a pointer index,
 * unary - on a 32-bit pointee, members of anonymous aggregates that share a
 * name with another member, and block-local names shadowing outer pointers. */

#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>

struct SB {
    int32_t m0;
    uint8_t m1;
    union {
        uint32_t m3;
        int8_t m2;
    };
    int32_t m4;
};
struct SQ {
    uint16_t m0 : 1;
    struct {
        uint16_t m1;
        uint16_t m2;
    };
};
union UQ {
    int16_t m0;
    int8_t m1;
    uint32_t m2;
};
struct SD {
    uint8_t m0[3];
    int16_t m1;
    uint32_t m2;
    int32_t m3;
};
struct SM {
    uint32_t m0;
    uint16_t m1;
    int16_t m2;
    uint16_t m3[4];
};
struct SN {
    struct {
        uint16_t m1;
        uint32_t m2;
    };
};
struct SO {
    uint32_t m0;
    int32_t m1;
    int32_t m2;
    uint16_t m3;
};
struct SP {
    int32_t m0;
};
union UL {
    uint8_t m0[2];
    uint16_t m1;
};

static uint8_t gb[4] = { 1, 2, 3, 4 };
static uint32_t gd8 = 0xffff;
static int gk;
static uint32_t ga4[8] = { 5, 32767, 0x12345, 0x80000001UL, 68, 7, 0x12345, 207 };
static int32_t gm3[4] = { -68, -100, 31, 1 };
static int32_t *gmp = &gm3[1];
static struct SP *gq0 = &(struct SP){ .m0 = 7 };
static uint16_t gu2[8];
static int32_t ga32[8];
static struct SN gsn = { 32767, 0x1b4bea8dUL };
static uint32_t gmix[4] = { 129, 0, 5, 2 };
static int32_t gneg[4] = { 435034761L, 15, -11, 1000 };
static union UL gul = { { 255, 255 } };
static uint32_t gul4[8] = { 257, 0xffffff80UL, 0x12345, 0x80000001UL, 68, 0xffffff9cUL, 0x12345, 207 };

static int16_t inc_dec_addr(int32_t x0)
{
    int32_t l1 = ++x0;
    return (((*&x0)--), (l1 -= ((uint16_t)1)));
}

static int32_t inc_dec_ptr(int32_t x0)
{
    int32_t l1 = ++x0;
    int32_t *p = &x0;
    (*p)--;
    return l1;
}

static int32_t post_dec_ptr(int32_t x0)
{
    int32_t l1 = x0++;
    int32_t *p = &x0;
    (*p)--;
    return l1;
}

static void cond_operand(void)
{
    {
        struct SB bs9 = { .m4 = 21930, .m1 = 1, .m0 = -128, .m3 = 31 };
        if (1 < (0 ? ((uint16_t)0) : bs9.m0)) {
        } else {
            gb[1] = 46;
        }
    }
}

static uint32_t vmix(const char *fmt, ...)
{
    va_list ap;
    uint32_t h = 7;

    va_start(ap, fmt);
    while (*fmt) {
        switch (*fmt++) {
        case 'i': h = h * 31u + (uint32_t)(int32_t)va_arg(ap, int); break;
        case 'u': h = h * 31u + (uint32_t)va_arg(ap, unsigned int); break;
        }
    }
    va_end(ap);
    return h;
}

static uint32_t wide_mod_arg(void)
{
    uint32_t r;
    {
        uint16_t *g3 = &(uint16_t){ 1 };
        r = vmix("uii", ((*(g3 + (((int32_t)100) & 0))) % ((uint16_t)(-350))), 1, 1);
    }
    return r;
}

static void unsigned_compare_member(void)
{
    {
        struct SD bs4 = { { 112, 178, 1 }, 16, 21930, 32767 };
        if ((&bs4)->m2 > ((int32_t)-2147483647)) gd8 = 1;
        if (bs4.m2 > ((int32_t)-2147483647)) gd8 += 2;
    }
}

static int32_t unresolved_pointer_index(void)
{
    if (1) {
    } else {
        for (int32_t i10 = 0; i10 < 1; i10++) {
            {
                register int32_t *bp13 = &ga32[3];
                bp13[i10] = 63;
            }
        }
    }
    return ga32[3];
}

static int setk(void)
{
    gk = 1;
    return 1;
}

static void negated_pointee(void)
{
    {
        uint32_t *bp9 = &ga4[1];
        uint32_t **bpp10 = &bp9;
        ((-(*(*bpp10))) <= 1) ? 1 : setk();
    }
    {
        uint32_t *bp9 = &ga4[1];
        uint32_t **bpp10 = &bp9;
        if ((-(*(*bpp10))) <= 1) gk += 10;
        if ((-(*bp9)) <= 1) gk += 100;
        if ((-(**bpp10)) <= 1) gk += 1000;
    }
}

static void anonymous_member_update(void)
{
    {
        struct SN *p = &gsn;
        (*p).m2 += 2;
    }
}

static uint8_t anonymous_member_divide(void)
{
    uint8_t r;
    {
        struct SM bs13 = { .m0 = 0xffffff1e, 0, .m3 = { 0xfffe, 0xbeef, 81, 100 } };
        r = (bs13.m0 / 177);
    }
    return r;
}

static void shadowed_global_pointer(void)
{
    {
        char gq0 = 1;
        (*(gmp + (((uint16_t)155) & 0))) = (((int32_t)1) + ((*&gq0) = ((uint16_t)1)));
    }
}

static void for_scope_comparison(uint32_t x3[static 2])
{
    int32_t cw18 = '\0';
    for (;;) {
        if ((++cw18) > 1) {
            break;
        }
        {
            struct SO f0 = { .m1 = -1, .m0 = 0xffffff5a, .m3 = 9029, .m2 = -375779963L };
            if (((~f0.m0) * gneg[0]) >= ((uint16_t)0)) {
                (*(x3 + (((int32_t)255) & 1))) = 1;
            }
        }
    }
}

static void shadowed_pointer_to_pointer(void)
{
    uint32_t *p6 = &gul4[3];
    uint32_t **pp7 = &p6;
    {
        uint16_t pp7[((gul.m1 / (p6[1] | 1)) & 3) + 2];
        pp7[1] = ((uint32_t)1);
        (&gul)->m1 = ((uint16_t)(pp7[1] - 1));
    }
}

static int32_t narrow_value_of_store(void)
{
    int32_t l2 = 128;
    {
        int8_t b4 = -93;
        {
            uint16_t *sq8 = &gu2[0];
            l2 -= ((*(++sq8)) = b4);
        }
    }
    return l2;
}

int main(void)
{
    printf("%d %ld %ld\n", (int)inc_dec_addr(1), (long)inc_dec_ptr(1), (long)post_dec_ptr(1));
    cond_operand();
    printf("%d\n", (int)gb[1]);
    printf("%lu\n", (unsigned long)wide_mod_arg());
    unsigned_compare_member();
    printf("%lu\n", (unsigned long)gd8);
    printf("%ld\n", (long)unresolved_pointer_index());
    negated_pointee();
    printf("%d\n", gk);
    anonymous_member_update();
    printf("%lu\n", (unsigned long)gsn.m2);
    printf("%d\n", (int)anonymous_member_divide());
    shadowed_global_pointer();
    printf("%ld\n", (long)gm3[1]);
    for_scope_comparison(&gmix[2]);
    printf("%lu\n", (unsigned long)gmix[3]);
    shadowed_pointer_to_pointer();
    printf("%u\n", (unsigned)gul.m1);
    printf("%ld\n", (long)narrow_value_of_store());
    return 0;
}
