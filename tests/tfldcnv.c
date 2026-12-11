/* tfldcnv: an explicit width conversion that only feeds an indirect store, a
 * shift count, a binary operand or a return value is folded into its consumer
 * when the folded form is no slower on any path and no larger.  Every role is
 * covered at function scope (fs_) and in a nested block (bs_), with narrow
 * values that carry high-byte debris after wrapping arithmetic (t++, t += k),
 * so a fold that promotes an unnormalized byte changes the output.  The cases
 * that must keep their conversion (16-bit divide and remainder, volatile and
 * bit-field stores, bool, pointer index, a conversion with two uses) and the
 * u8 loop counter after n++ follow.  Each function runs 8 inputs and prints
 * the hash of its results for both scopes; the two must agree. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define FN(NAME, RET, PARAMS, DECL, STMT) \
static RET fs_##NAME PARAMS { DECL STMT } \
static RET bs_##NAME PARAMS { { DECL STMT } }

#define RUN1(NAME, RT, T1, TAB) \
    do { \
        uint32_t ha = 1, hb = 1; \
        int i; \
        for (i = 0; i < 8; ++i) { \
            ha = ha * 31UL + (uint32_t)(RT)fs_##NAME((T1)TAB[i]); \
            hb = hb * 31UL + (uint32_t)(RT)bs_##NAME((T1)TAB[i]); \
        } \
        report(#NAME, ha, hb); \
    } while (0)

#define RUN2(NAME, RT, T1, TAB1, T2, TAB2) \
    do { \
        uint32_t ha = 1, hb = 1; \
        int i; \
        for (i = 0; i < 8; ++i) { \
            ha = ha * 31UL + (uint32_t)(RT)fs_##NAME((T1)TAB1[i], (T2)TAB2[(i + 3) & 7]); \
            hb = hb * 31UL + (uint32_t)(RT)bs_##NAME((T1)TAB1[i], (T2)TAB2[(i + 3) & 7]); \
        } \
        report(#NAME, ha, hb); \
    } while (0)

#define RUNS(NAME, DT, ST, TAB) \
    do { \
        uint32_t ha = 1, hb = 1; \
        int i; \
        for (i = 0; i < 8; ++i) { \
            DT a = (DT)0x5a5a, b = (DT)0x5a5a; \
            fs_##NAME(&a, (ST)TAB[i]); \
            bs_##NAME(&b, (ST)TAB[i]); \
            ha = ha * 31UL + (uint32_t)a; \
            hb = hb * 31UL + (uint32_t)b; \
        } \
        report(#NAME, ha, hb); \
    } while (0)

#define RUNG(NAME, ST, TAB) \
    do { \
        uint32_t ha = 1, hb = 1; \
        int i; \
        for (i = 0; i < 8; ++i) { \
            clear_dests(); \
            fs_##NAME((ST)TAB[i]); \
            ha = ha * 31UL + dest_hash(); \
            clear_dests(); \
            bs_##NAME((ST)TAB[i]); \
            hb = hb * 31UL + dest_hash(); \
        } \
        report(#NAME, ha, hb); \
    } while (0)

static const uint8_t tb8[8] = { 0, 1, 2, 127, 128, 200, 254, 255 };
static const int8_t ts8[8] = { 0, 1, -1, 126, 127, -127, -128, -2 };
static const int8_t tp8[8] = { 0, 1, 2, 3, 60, 100, 126, 127 };
static const uint16_t tw16[8] = { 0, 1, 255, 256, 1000, 40000, 65534, 65535 };
static const int16_t ts16[8] = { 0, 1, -1, 255, -256, 300, 32767, -32768 };
static const uint32_t td32[8] = { 0UL, 1UL, 65535UL, 65536UL, 305419896UL,
                                  2147483647UL, 3000000000UL, 4294967295UL };
static const uint8_t tc[8] = { 6, 7, 8, 9, 10, 11, 12, 14 };
static const int32_t tl[8] = { 0, 1, 2, 5, 8, 10, 12, 15 };
static const int32_t tl8[8] = { 0, 1, 2, 3, 4, 5, 6, 8 };
static uint8_t big[300];
static int32_t g32;
static int32_t a32[3];
static int16_t qs[4];

struct bf { uint16_t lo : 5; uint16_t hi : 11; };
struct pair { int16_t m; };

static void clear_dests(void)
{
    g32 = 0x5a5a5a5aL;
    a32[0] = a32[1] = a32[2] = 0x2b2b2b2bL;
}

static uint32_t dest_hash(void)
{
    return (uint32_t)g32 + 3UL * (uint32_t)a32[0] + 5UL * (uint32_t)a32[1] +
           7UL * (uint32_t)a32[2];
}

static void report(const char *name, uint32_t a, uint32_t b)
{
    printf("%s %lu %lu%s\n", name, (unsigned long)a, (unsigned long)b,
           a == b ? "" : " MISMATCH");
}

/* indirect-store value, widened 1 or 2 -> 2 or 4 bytes */
FN(r1_u8_u16, void, (uint16_t *p, uint8_t v),
   uint8_t t = (uint8_t)(v + 3);, *p = t;)
FN(r1_u8_u32, void, (uint32_t *p, uint8_t v), uint8_t t = v; t++;, *p = t;)
FN(r1_s8_s16, void, (int16_t *p, int8_t v), int8_t t = v; t--;, *p = t;)
FN(r1_u16_u32, void, (uint32_t *p, uint16_t v),
   uint16_t t = (uint16_t)(v + 1);, *p = t;)
FN(r1_s16_s32, void, (int32_t *p, int16_t v),
   int16_t t = v; t = (int16_t)(t * 3);, *p = t;)
FN(r1_g_s16, void, (int16_t x), int16_t b = x;, g32 = b; a32[1] = b;)
FN(r1_g_u16, void, (uint16_t x), uint16_t b = x; b += 9;, g32 = b; a32[2] = b;)
FN(r1_g_u8, void, (uint8_t x), uint8_t b = x; b++;, g32 = b; a32[0] = b;)
FN(r1_g_s8, void, (int8_t x), int8_t b = x; b--;, g32 = b; a32[1] = b;)

/* shift count of any integer type, narrowed or widened to at most 2 bytes */
FN(r2_u8, uint16_t, (uint16_t x, uint8_t c),
   uint8_t k = c; k += 250;, return (uint16_t)(x << k);)
FN(r2_i16, uint16_t, (uint16_t x, int16_t c),
   int16_t k = c; k -= 6;, return (uint16_t)(x << k);)
FN(r2_u32, uint32_t, (uint32_t x, uint32_t c),
   uint32_t k = c; k -= 6;, return x >> k;)
FN(r2_u8x, uint16_t, (uint8_t x, uint8_t c),
   uint8_t k = c; k += 250;, return (uint16_t)(x << k);)
FN(r2_long, uint16_t, (uint16_t a, int32_t b),
   uint16_t ka = a; int32_t kb = b;, return (uint16_t)(ka << kb);)
FN(r2_long_r, uint16_t, (uint16_t a, int32_t b),
   uint16_t ka = a; int32_t kb = b;, return (uint16_t)(ka >> kb);)
FN(r2_long_byte, uint8_t, (int8_t a, int32_t b),
   int8_t ka = a; int32_t kb = b;, return (uint8_t)(ka << kb);)

/* non-shift binary operand whose conversion width is the computation width */
FN(r4_add_u8, uint16_t, (uint8_t a, uint8_t b),
   uint8_t t = a; t++;, return (uint16_t)(t + b);)
FN(r4_sub_s8, int16_t, (int8_t a, int8_t b),
   int8_t t = a; t--;, return (int16_t)(t - b);)
FN(r4_add_u16_u32, uint32_t, (uint16_t a, uint32_t b),
   uint16_t t = a; t += 7;, return (uint32_t)t + b;)
FN(r4_mod_u16_u32, uint32_t, (uint32_t a, uint16_t b),
   uint16_t t = b; t |= 1;, return a % t;)
FN(r4_mul_u8, uint16_t, (uint8_t a, uint8_t b),
   uint8_t t = a; t += 1;, return (uint16_t)(t * b);)
FN(r4_cmp_u8, uint16_t, (uint8_t a, uint8_t b),
   uint8_t t = a; t += 2;, return t < b ? 1 : 2;)
FN(r4_elem, uint32_t, (int16_t a, uint32_t b),
   uint32_t kb = b; qs[2] = a;, return (uint32_t)(qs[2] -= kb);)

/* return value widened 1 -> 2 bytes */
FN(r8_u8, uint16_t, (uint8_t v), uint8_t t = v; t += 5;, return t;)
FN(r8_s8, int16_t, (int8_t v), int8_t t = v; t -= 5;, return t;)
FN(r8_char, int16_t, (char v), char t = v; t++;, return t;)
FN(r8_u8_clean, uint16_t, (uint8_t v), uint8_t t = v;, return t;)
FN(r8_pair, int16_t, (int16_t n, struct pair p), uint8_t q = (uint8_t)n; q += 4;, return q;)

/* conversions that must stay */
FN(n_div16, uint16_t, (uint16_t a, uint8_t b),
   uint8_t t = b; t |= 1;, return (uint16_t)(a / t) + (uint16_t)(a % t);)
FN(n_volatile, void, (volatile uint16_t *p, uint8_t v),
   uint8_t t = (uint8_t)(v + 1);, *p = t;)
FN(n_bool, uint16_t, (uint8_t a, uint8_t b),
   bool z = a;, return (uint16_t)(z + b);)
FN(n_index, uint16_t, (uint8_t *q, uint8_t i),
   uint8_t t = i; t += 1;, return (uint16_t)((q + t) - q);)
FN(n_bitfield, uint16_t, (struct bf *s, uint8_t v),
   uint8_t t = v; t += 1;, s->lo = t; return (uint16_t)(s->lo + 3 * s->hi);)
FN(n_two_uses, uint16_t, (uint32_t *p, uint8_t v),
   uint8_t t = v; t++; uint16_t w = t;, *p = w; return (uint16_t)(w + 1);)

static unsigned for_uchar(void)
{
    unsigned r = 0;

    for (unsigned char n = 253; n != 2; n++)
        r += (unsigned)n;
    return r;
}

static unsigned while_uchar(void)
{
    unsigned r = 0;
    unsigned char n = 253;

    while (n != 2) {
        r += n;
        n++;
    }
    return r;
}

static unsigned block_uchar(void)
{
    unsigned r = 0;

    { unsigned char n = 254; do { r += n; n++; } while (n != 3); }
    return r;
}

static void runs(void)
{
    int i;

    RUNS(r1_u8_u16, uint16_t, uint8_t, tb8);
    RUNS(r1_u8_u32, uint32_t, uint8_t, tb8);
    RUNS(r1_s8_s16, int16_t, int8_t, ts8);
    RUNS(r1_u16_u32, uint32_t, uint16_t, tw16);
    RUNS(r1_s16_s32, int32_t, int16_t, ts16);
    RUNG(r1_g_s16, int16_t, ts16);
    RUNG(r1_g_u16, uint16_t, tw16);
    RUNG(r1_g_u8, uint8_t, tb8);
    RUNG(r1_g_s8, int8_t, ts8);
    RUN2(r2_u8, uint16_t, uint16_t, tw16, uint8_t, tc);
    RUN2(r2_i16, uint16_t, uint16_t, tw16, int16_t, tc);
    RUN2(r2_u32, uint32_t, uint32_t, td32, uint32_t, tc);
    RUN2(r2_u8x, uint16_t, uint8_t, tb8, uint8_t, tc);
    RUN2(r2_long, uint16_t, uint16_t, tw16, int32_t, tl);
    RUN2(r2_long_r, uint16_t, uint16_t, tw16, int32_t, tl);
    RUN2(r2_long_byte, uint8_t, int8_t, tp8, int32_t, tl8);
    RUN2(r4_add_u8, uint16_t, uint8_t, tb8, uint8_t, tb8);
    RUN2(r4_sub_s8, int16_t, int8_t, ts8, int8_t, ts8);
    RUN2(r4_add_u16_u32, uint32_t, uint16_t, tw16, uint32_t, td32);
    RUN2(r4_mod_u16_u32, uint32_t, uint32_t, td32, uint16_t, tw16);
    RUN2(r4_mul_u8, uint16_t, uint8_t, tb8, uint8_t, tb8);
    RUN2(r4_cmp_u8, uint16_t, uint8_t, tb8, uint8_t, tb8);
    RUN2(r4_elem, uint32_t, int16_t, ts16, uint32_t, td32);
    RUN1(r8_u8, uint16_t, uint8_t, tb8);
    RUN1(r8_s8, int16_t, int8_t, ts8);
    RUN1(r8_char, int16_t, char, ts8);
    RUN1(r8_u8_clean, uint16_t, uint8_t, tb8);
    {
        uint32_t ha = 1, hb = 1;
        struct pair p = { 9 };

        for (i = 0; i < 8; ++i) {
            ha = ha * 31UL + (uint32_t)fs_r8_pair(ts16[i], p);
            hb = hb * 31UL + (uint32_t)bs_r8_pair(ts16[i], p);
        }
        report("r8_pair", ha, hb);
    }
    RUN2(n_div16, uint16_t, uint16_t, tw16, uint8_t, tb8);
    RUNS(n_volatile, uint16_t, uint8_t, tb8);
    RUN2(n_bool, uint16_t, uint8_t, tb8, uint8_t, tb8);
    for (i = 0; i < 300; ++i)
        big[i] = (uint8_t)i;
    {
        uint32_t ha = 1, hb = 1;
        static const uint8_t idx[8] = { 0, 1, 2, 100, 128, 200, 254, 255 };

        for (i = 0; i < 8; ++i) {
            ha = ha * 31UL + fs_n_index(big, idx[i]);
            hb = hb * 31UL + bs_n_index(big, idx[i]);
        }
        report("n_index", ha, hb);
    }
    {
        uint32_t ha = 1, hb = 1;
        struct bf a, b;

        a.lo = 0; a.hi = 0; b.lo = 0; b.hi = 0;
        for (i = 0; i < 8; ++i) {
            a.hi = (uint16_t)(i * 5);
            b.hi = (uint16_t)(i * 5);
            ha = ha * 31UL + fs_n_bitfield(&a, tb8[i]);
            hb = hb * 31UL + bs_n_bitfield(&b, tb8[i]);
        }
        report("n_bitfield", ha, hb);
    }
    {
        uint32_t ha = 1, hb = 1;
        uint32_t da = 0, db = 0;
        uint32_t ra, rb;

        for (i = 0; i < 8; ++i) {
            ra = fs_n_two_uses(&da, tb8[i]);
            rb = bs_n_two_uses(&db, tb8[i]);
            ha = ha * 31UL + ra + da;
            hb = hb * 31UL + rb + db;
        }
        report("n_two_uses", ha, hb);
    }
}

int main(void)
{
    runs();
    printf("loops %u %u %u\n", for_uchar(), while_uchar(), block_uchar());
    return 0;
}
