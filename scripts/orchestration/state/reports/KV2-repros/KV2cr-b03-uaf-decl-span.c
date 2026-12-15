#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>

typedef uint8_t TA;
typedef int16_t TB;
struct P { uint8_t a; uint16_t b; uint32_t c; };
uint32_t gh;
unsigned char r = (unsigned char)0u;
int32_t j = (int32_t)5u;
unsigned char x = (unsigned char)5u;
uint8_t c = (uint8_t)1u;
uint32_t p = (uint32_t)1u;
uint16_t n = (uint16_t)1u;
int16_t t = (int16_t)5u;
unsigned char a = (unsigned char)77u;
uint16_t ga[4] = { 1, 2, 3, 4 };
struct P gp = { 1, 2, 3 };

static void pr(uint32_t v) { printf("%lu\n", (unsigned long)v); }
static struct P mkp(uint8_t a, uint32_t c) { struct P p; p.a = a; p.b = (uint16_t)(c * 3U); p.c = c ^ 5U; return p; }
static void b_c(char *p, uint32_t k) { *p = (char)(*p + k); }
static void b_s16(int16_t *p, uint32_t k) { *p = (int16_t)(*p + k); }
static void b_s32(int32_t *p, uint32_t k) { *p = (int32_t)(*p + k); }
static void b_s8(int8_t *p, uint32_t k) { *p = (int8_t)(*p + k); }
static void b_u16(uint16_t *p, uint32_t k) { *p = (uint16_t)(*p + k); }
static void b_u32(uint32_t *p, uint32_t k) { *p = (uint32_t)(*p + k); }
static void b_u8(uint8_t *p, uint32_t k) { *p = (uint8_t)(*p + k); }


static uint32_t rc1(uint32_t n)
{
    uint8_t v = (uint8_t)(n * 3U);
    uint32_t r = 0U;
    if (n != 0U) {
        uint16_t v = (uint16_t)(n * 300U);
        r = rc1(n - 1U);
        v += 7;
        r += v;
    }
    v++;
    return r + v;
}

static uint32_t rc2(uint32_t n, uint8_t k)
{
    int8_t t = (int8_t)(n + k);
    if (n == 0U)
        return (uint32_t)t;
    {
        int16_t t2 = (int16_t)(t * 100);
        uint32_t r = rc2(n - 1U, (uint8_t)(k + 1));
        t2 += (int16_t)r;
        t++;
        return r + (uint32_t)t2 + (uint32_t)t;
    }
}


static uint32_t in1(uint32_t a) { return a * 3U + 1U; }
static uint32_t in2(uint32_t a, uint32_t b) { return (a ^ b) + (a & 7U); }
static uint8_t in3(uint8_t x) { return (uint8_t)(x + 5); }
static uint32_t in4(uint32_t i) { return in1(i) + in2(i, 3U); }

static uint32_t f0(uint8_t k, int16_t i)
{
    uint32_t acc = 33U;
    k &= (((uint32_t)sizeof(k) <= (uint32_t)sizeof(i) ? (uint32_t)((uint32_t)i != (uint32_t)ga[(((uint32_t)2U)) & 3] || ((uint32_t)j) != 0U) : ((uint32_t)sizeof(t) >> ((uint32_t)c & 7U))) >> ((((uint32_t)j + (uint32_t)k) >> ((((uint32_t)9U) & ((uint32_t)0U)) & 7U)) & 7U));
    k = (uint8_t)((uint32_t)x);
    --(i);
    int32_t b = (int32_t)((uint32_t)x);
    k *= ((((uint32_t)t & (uint32_t)c) | ((uint32_t)t != (uint32_t)sizeof(x) && (((uint32_t)257U)) != 0U ? (uint32_t)t : ((uint32_t)1U))) & (uint32_t)((uint32_t)sizeof(k) >= (uint32_t)n));
    switch ((((((uint32_t)ga[((uint32_t)t) & 3] + (uint32_t)b) * ((uint32_t)ga[((uint32_t)k) & 3] < (uint32_t)c ? (uint32_t)c : (uint32_t)a)) ^ (uint32_t)sizeof(r))) & 3U) {
        case 0: ;
            {
                i |= (((uint32_t)sizeof(p) == ((uint32_t)2U) ? ((uint32_t)x != (uint32_t)ga[((uint32_t)sizeof(i)) & 3] || ((uint32_t)t) != 0U ? (uint32_t)sizeof(c) : (uint32_t)t) : ((uint32_t)t * ((uint32_t)3U))) | ((((uint32_t)sizeof(a) & ((uint32_t)255U)) ? ((uint32_t)5U) : (uint32_t)(sizeof(ga) / sizeof(ga[0]))) & (uint32_t)sizeof(a)));
            }
            break;
        case 3: ;
            TB s1 = (int16_t)(((uint32_t)sizeof(a) & (uint32_t)i));
            s1 = (int16_t)((uint32_t)s1 + 1U);
            acc += (uint32_t)s1;
            {
                b_u8(&k, ((uint32_t)k << (((uint32_t)9U) & 7U)));
            }
        default: ;
            i -= (uint32_t)i;
    }
    switch ((((uint32_t)(((uint32_t)sizeof(b) & ((uint32_t)257U))) * ((uint32_t)31U))) & 3U) {
        TB q;
        case 1: ;
            q = (int16_t)(((uint32_t)sizeof(t) | ((uint32_t)255U)));
            uint8_t s2 = (uint8_t)(((uint32_t)n + in4((uint32_t)(sizeof(ga) / sizeof(ga[0])))));
            s2 = (uint8_t)((uint32_t)s2 + 1U);
            acc += (uint32_t)s2;
            {
                if ((((uint32_t)ga[((uint32_t)i) & 3] < (uint32_t)n ? ((uint32_t)17U) : ((uint32_t)sizeof(i) ^ (uint32_t)ga[((uint32_t)sizeof(a)) & 3])) & ((uint32_t)1000U))) return ((((uint32_t)sizeof(i) + (uint32_t)sizeof(x)) + ((uint32_t)x >> ((uint32_t)x & 7U))) << (((uint32_t)ga[((uint32_t)b) & 3] + ((uint32_t)n | (uint32_t)j)) & 7U));
            }
        case 2: ;
            q = (int16_t)(((uint32_t)i * (uint32_t)r));
            {
                k = (uint8_t)(((uint32_t)15U) <= ((uint32_t)ga[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 3] >> ((uint32_t)((int32_t)((uint32_t)0U) < (int32_t)(uint32_t)q) & 7U)) ? ((((uint32_t)sizeof(a) << ((uint32_t)q & 7U)) ^ ((uint32_t)sizeof(j) * (uint32_t)sizeof(x))) - (((uint32_t)j << ((uint32_t)r & 7U)) ^ ((uint32_t)9U))) : ((uint32_t)t & (((uint32_t)j & ((uint32_t)255U)) << ((uint32_t)k & 7U))));
                b = (int32_t)((((uint32_t)sizeof(r) - ((uint32_t)ga[((uint32_t)sizeof(k)) & 3] >> ((uint32_t)r & 7U))) | (((uint32_t)j >> ((uint32_t)sizeof(p) & 7U)) ^ (((uint32_t)17U) << ((uint32_t)(sizeof(ga) / sizeof(ga[0])) & 7U)))));
                static int32_t t = (int32_t)7U;
            }
            break;
        case 0: ;
            q = (int16_t)(in4((uint32_t)sizeof(j)));
            uint32_t s3 = (uint32_t)((uint32_t)ga[(in4((uint32_t)ga[(((uint32_t)31U)) & 3])) & 3]);
            s3 = (uint32_t)((uint32_t)s3 + 1U);
            acc += (uint32_t)s3;
            {
                b = (int32_t)((uint32_t)j != (((uint32_t)x * (uint32_t)sizeof(r)) + (uint32_t)n) || ((uint32_t)ga[((uint32_t)r) & 3]) != 0U ? (uint32_t)ga[(((uint32_t)sizeof(i) >= (uint32_t)ga[((uint32_t)sizeof(r)) & 3] ? (uint32_t)a : (uint32_t)sizeof(r))) & 3] : ((uint32_t)t * (((uint32_t)k ^ (uint32_t)i) << ((uint32_t)(sizeof(ga) / sizeof(ga[0])) & 7U))));
                typedef int16_t TA;
            }
        case 3: ;
            q = (int16_t)(((uint32_t)7U));
            int16_t s4 = (int16_t)((uint32_t)sizeof(t));
            s4 = (int16_t)((uint32_t)s4 + 1U);
            acc += (uint32_t)s4;
            {
                i ^= (in4((uint32_t)ga[(((uint32_t)0U)) & 3]) < ((uint32_t)p | (uint32_t)sizeof(j)) ? ((uint32_t)5U) : (uint32_t)sizeof(q));
                i = (int16_t)(((uint32_t)((uint32_t)p != (uint32_t)b && ((uint32_t)q) != 0U) | (uint32_t)j));
                q *= (uint32_t)p;
            }
            break;
        default: ;
            q = (int16_t)(((uint32_t)t * (uint32_t)sizeof(b)));
            k = (uint8_t)((uint32_t)((uint32_t)t < (uint32_t)sizeof(r)) >= (uint32_t)b ? ((((uint32_t)sizeof(r) >> ((uint32_t)k & 7U)) - (uint32_t)sizeof(k)) & (uint32_t)(((uint32_t)15U) > ((uint32_t)255U))) : (((uint32_t)t | (uint32_t)b) != ((uint32_t)100U) && ((uint32_t)((uint32_t)t != (uint32_t)ga[((uint32_t)ga[((uint32_t)sizeof(k)) & 3]) & 3] || ((uint32_t)sizeof(i)) != 0U)) != 0U ? (uint32_t)((uint32_t)c != (uint32_t)c && ((uint32_t)x) != 0U) : (uint32_t)a));
    }
    return acc ^ (((uint32_t)ga[((uint32_t)p) & 3] - ((uint32_t)9U)) >= ((int32_t)(uint32_t)c < (int32_t)(uint32_t)sizeof(b) ? ((uint32_t)5U) : (uint32_t)n) ? ((uint32_t)257U) : (((uint32_t)ga[((uint32_t)r) & 3] * (uint32_t)ga[((uint32_t)p) & 3]) + (in2((uint32_t)sizeof(n), (uint32_t)ga[((uint32_t)sizeof(c)) & 3]) + ((uint32_t)100U))));
}

static uint32_t f1(int16_t b, uint8_t p, unsigned char r)
{
    uint32_t acc = 35U;
    struct P k = { (uint8_t)((uint32_t)(in1(((uint32_t)17U)) < (uint32_t)j)), (uint16_t)(((uint32_t)a >> ((uint32_t)n & 7U))), (uint32_t)j };
    p += (uint32_t)(((uint32_t)p << ((uint32_t)k.b & 7U)) == (uint32_t)k.a);
    {
        uint8_t w5 = 0;
        do {
            w5++;
            if ((uint32_t)p != (((uint32_t)x + (uint32_t)n) - (uint32_t)((uint32_t)a != ((uint32_t)255U))) || ((uint32_t)ga[((uint32_t)j) & 3]) != 0U) return (uint32_t)p;
            int16_t *q = &b;
        } while (w5 < 2);
    }
    for (uint32_t p = 0; p < 4; p++) {
        r = (unsigned char)(((((uint32_t)k.a & (uint32_t)ga[((uint32_t)b) & 3]) + ((uint32_t)c << ((uint32_t)r & 7U))) - (uint32_t)((((uint32_t)1000U) & ((uint32_t)4095U)))));
        TB r[4] = { (int16_t)((uint32_t)7U), (int16_t)((uint32_t)4095U), (int16_t)((uint32_t)255U), (int16_t)((uint32_t)1U) };
        {
            uint8_t w6 = 0;
            while (w6 < 2) {
                w6++;
                if ((uint32_t)c == (((uint32_t)sizeof(x) == (uint32_t)b ? (uint32_t)ga[((uint32_t)b) & 3] : (uint32_t)k.b) >> ((uint32_t)n & 7U))) {
                    switch ((((((uint32_t)x << ((uint32_t)a & 7U)) & (uint32_t)p) ^ (((uint32_t)sizeof(b) & (uint32_t)n) >> (((uint32_t)100U) & 7U)))) & 3U) {
                        int16_t y;
                        case 3: ;
                            y = (int16_t)((uint32_t)x);
                            {
                                y ^= (uint32_t)(((uint32_t)sizeof(t) ^ (uint32_t)k.a) > (uint32_t)(sizeof(r) / sizeof(r[0])));
                                extern int32_t j;
                                char r[8] = { (char)((uint32_t)0U), (char)((uint32_t)31U), (char)((uint32_t)31U), (char)((uint32_t)5U), (char)((uint32_t)2U), (char)((uint32_t)0U), (char)((uint32_t)3U), (char)((uint32_t)15U) };
                            }
                            break;
                        case 0: ;
                            y = (int16_t)(((int32_t)(uint32_t)b < (int32_t)in2((uint32_t)k.c, (uint32_t)x) ? (uint32_t)r[(((uint32_t)1U)) & 3] : (uint32_t)n));
                            uint32_t s7 = (uint32_t)((uint32_t)(((uint32_t)0U) == (uint32_t)p));
                            s7 = (uint32_t)((uint32_t)s7 + 1U);
                            acc += (uint32_t)s7;
                            {
                                b += ((uint32_t)3U);
                            }
                            break;
                        case 2: ;
                            y = (int16_t)(((uint32_t)x - (uint32_t)j));
                            {
                                y = (int16_t)(((uint32_t)y & (uint32_t)n));
                                uint16_t *q = ga;
                                y = (int16_t)(((uint32_t)5U) != ((uint32_t)(sizeof(r) / sizeof(r[0])) ^ ((uint32_t)k.c >> ((uint32_t)q[((uint32_t)sizeof(b)) & 3] & 7U))) ? (((((uint32_t)1000U) & ((uint32_t)4095U)) ? ((uint32_t)5U) : (((uint32_t)7U) | (uint32_t)t)) >> (((uint32_t)((int32_t)(uint32_t)b < (int32_t)(uint32_t)r[((uint32_t)r[((uint32_t)b) & 3]) & 3]) & ((uint32_t)b * (uint32_t)c)) & 7U)) : (uint32_t)ga[((((uint32_t)17U) * (uint32_t)k.b)) & 3]);
                            }
                            break;
                        default: ;
                            y = (int16_t)(((int32_t)(uint32_t)r[((uint32_t)n) & 3] < (int32_t)(uint32_t)k.a ? (uint32_t)ga[((uint32_t)c) & 3] : ((uint32_t)1000U)));
                            b = (int16_t)(((uint32_t)3U));
                    }
                    extern int32_t j;
                }
                uint16_t i = (uint16_t)(((uint32_t)(((uint32_t)x & ((uint32_t)1U))) | (uint32_t)(((uint32_t)1000U) < (uint32_t)j)));
                i = (uint16_t)((((uint32_t)k.a & (uint32_t)k.b) ^ ((uint32_t)p < (uint32_t)ga[((uint32_t)t) & 3] ? (uint32_t)x : (uint32_t)i)) > ((uint32_t)n << (((uint32_t)1000U) & 7U)) ? ((uint32_t)1000U) : (((uint32_t)((uint32_t)k.c < ((uint32_t)257U)) << ((uint32_t)ga[((uint32_t)p) & 3] & 7U)) ^ (((uint32_t)i << ((uint32_t)(sizeof(ga) / sizeof(ga[0])) & 7U)) * (((uint32_t)3U) >> (((uint32_t)100U) & 7U)))));
            }
        }
        b_s16(&b, ((uint32_t)b | ((uint32_t)15U)));
    }
    extern unsigned char x;
    return acc ^ ((((uint32_t)ga[(((uint32_t)257U)) & 3] - (uint32_t)sizeof(j)) >> (((uint32_t)b * in4((uint32_t)sizeof(p))) & 7U)) + (((uint32_t)0U) << ((uint32_t)k.b & 7U)));
}

static uint32_t f2(int8_t c, TB b)
{
    uint32_t acc = 1U;
    for (TB k = 0; k < 3; k++) {
        {
            ++(b);
            acc = acc * 31U + (uint32_t)sizeof(k);
            if (((uint32_t)((uint32_t)k > ((uint32_t)17U)) & ((uint32_t)31U))) goto L8;
            {
                if ((int32_t)(uint32_t)r < (int32_t)((uint32_t)15U)) return (uint32_t)ga[(((uint32_t)sizeof(p) <= (uint32_t)(sizeof(ga) / sizeof(ga[0])) ? (uint32_t)ga[((uint32_t)t) & 3] : (uint32_t)a)) & 3];
                --(c);
            }
            ((b)++, c = (int8_t)(((int32_t)(((uint32_t)sizeof(a) & ((uint32_t)2U)) ? (uint32_t)x : (uint32_t)sizeof(r)) < (int32_t)(uint32_t)c ? ((uint32_t)((uint32_t)(sizeof(ga) / sizeof(ga[0])) < (uint32_t)p) >> (((uint32_t)j < ((uint32_t)15U) ? (uint32_t)k : in1((uint32_t)ga[(((uint32_t)7U)) & 3])) & 7U)) : ((uint32_t)((int32_t)(uint32_t)ga[((uint32_t)r) & 3] < (int32_t)(uint32_t)t) << ((uint32_t)ga[((uint32_t)r) & 3] & 7U)))));
            if ((((uint32_t)((int32_t)(uint32_t)j < (int32_t)(uint32_t)b) >> ((((uint32_t)x & ((uint32_t)31U)) ? (uint32_t)r : ((uint32_t)9U)) & 7U)) & ((uint32_t)255U))) goto I9;
            {
                uint32_t r = (uint32_t)((uint32_t)x);
                acc += (uint32_t)r;
                I9: r = (uint32_t)(((uint32_t)1U));
                for (uint16_t y = 0; y < 3; y++) {
                    c -= (((((uint32_t)100U) >> ((uint32_t)sizeof(j) & 7U)) - (((uint32_t)17U) < (uint32_t)sizeof(j) ? (uint32_t)(sizeof(ga) / sizeof(ga[0])) : (uint32_t)sizeof(x))) ^ (uint32_t)p);
                    b = (int16_t)((uint32_t)((int32_t)((uint32_t)sizeof(j) - (uint32_t)ga[((uint32_t)p) & 3]) < (int32_t)((uint32_t)sizeof(y) << ((uint32_t)y & 7U))));
                    b = (int16_t)((((((uint32_t)2U) | (uint32_t)sizeof(p)) - (uint32_t)k) >> (((uint32_t)sizeof(b) ^ (((uint32_t)3U) | ((uint32_t)7U))) & 7U)));
                }
                c = (int8_t)((uint32_t)ga[(((uint32_t)n * (uint32_t)ga[(((uint32_t)9U)) & 3])) & 3]);
                r <<= 0;
            }
        }
        L8: ;
        b = (int16_t)(f1(((int32_t)(uint32_t)sizeof(b) < (int32_t)((uint32_t)9U) ? (uint32_t)sizeof(c) : (uint32_t)j), (uint32_t)((uint32_t)n > (uint32_t)ga[(((uint32_t)9U)) & 3]), ((uint32_t)ga[((uint32_t)c) & 3] ^ (uint32_t)sizeof(j))));
        if ((int32_t)((uint32_t)r != (uint32_t)ga[((uint32_t)b) & 3] && ((uint32_t)(sizeof(ga) / sizeof(ga[0]))) != 0U ? ((uint32_t)ga[(((uint32_t)2U)) & 3] << ((uint32_t)r & 7U)) : (uint32_t)ga[(in1((uint32_t)sizeof(t))) & 3]) < (int32_t)((uint32_t)sizeof(n) - ((uint32_t)sizeof(p) ^ (uint32_t)n))) goto I10;
        {
            int32_t z = (int32_t)(((uint32_t)sizeof(j) | (uint32_t)ga[(((uint32_t)9U)) & 3]));
            acc += (uint32_t)z;
            I10: z = (int32_t)(((uint32_t)5U));
            c = (int8_t)((uint32_t)a);
            if (in4(((uint32_t)100U)) != ((uint32_t)z >> (((uint32_t)r != (uint32_t)p || ((uint32_t)r) != 0U ? (uint32_t)b : (uint32_t)a) & 7U)) && (((((uint32_t)1U) ^ (uint32_t)sizeof(b)) >> (((uint32_t)b | (uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 7U))) != 0U) {
                {
                    z |= ((((uint32_t)sizeof(x) & (uint32_t)sizeof(r)) >> ((in2((uint32_t)z, (uint32_t)sizeof(n)) ^ (uint32_t)p) & 7U)) + (uint32_t)ga[((uint32_t)j) & 3]);
                    z = (int32_t)((uint32_t)((int32_t)((uint32_t)a < (uint32_t)ga[((uint32_t)t) & 3] ? (uint32_t)ga[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 3] : (uint32_t)sizeof(p)) < (int32_t)((uint32_t)sizeof(p) - ((uint32_t)257U))));
                    const int16_t y = (int16_t)(((uint32_t)sizeof(k) < (((uint32_t)3U) | (uint32_t)t) ? (((uint32_t)3U) ^ ((uint32_t)a - (uint32_t)ga[((uint32_t)b) & 3])) : (((uint32_t)1U) != (uint32_t)ga[((uint32_t)z) & 3] ? ((uint32_t)ga[((uint32_t)ga[((uint32_t)sizeof(n)) & 3]) & 3] + (uint32_t)(sizeof(ga) / sizeof(ga[0]))) : (((uint32_t)257U) * ((uint32_t)2U)))));
                    c *= ((int32_t)(uint32_t)a < (int32_t)(uint32_t)sizeof(t) ? (in2((uint32_t)a, (uint32_t)ga[((uint32_t)ga[((uint32_t)ga[(((uint32_t)100U)) & 3]) & 3]) & 3]) ^ ((uint32_t)100U)) : (((uint32_t)x + ((uint32_t)1U)) + ((uint32_t)sizeof(k) & ((uint32_t)4095U))));
                    uint8_t q[4] = { (uint8_t)((uint32_t)1U) };
                }
                z = (int32_t)((uint32_t)sizeof(b));
            } else {
                if (((uint32_t)sizeof(x) & ((uint32_t)31U))) return ((uint32_t)((uint32_t)p < (uint32_t)b) << (((uint32_t)1000U) & 7U));
            }
        }
        switch (((uint32_t)sizeof(x)) & 3U) {
            case 0: ;
                TB s11 = (int16_t)((uint32_t)((uint32_t)p != ((uint32_t)100U) || ((uint32_t)sizeof(b)) != 0U));
                s11 = (int16_t)((uint32_t)s11 + 1U);
                acc += (uint32_t)s11;
                {
                    if (((((uint32_t)j - (uint32_t)b) + (uint32_t)sizeof(b)) & ((uint32_t)100U))) goto I12;
                    {
                        uint32_t j = (uint32_t)(((uint32_t)t + ((uint32_t)9U)));
                        acc += (uint32_t)j;
                        I12: j = (uint32_t)(((uint32_t)255U));
                        acc = acc * 31U + (uint32_t)sizeof(k);
                        acc = acc * 31U + ((uint32_t)((uint32_t)k < (uint32_t)(sizeof(ga) / sizeof(ga[0]))) & ((((uint32_t)100U) ^ (uint32_t)n) ^ (uint32_t)n));
                    }
                    b = (int16_t)((uint32_t)sizeof(a));
                    enum { p = 2, b = 12 };
                }
                break;
            case 3: ;
                {
                    acc = acc * 31U + (uint32_t)((((uint32_t)sizeof(j) << ((uint32_t)j & 7U)) & ((uint32_t)255U)));
                    TA j = (uint8_t)((((uint32_t)sizeof(b) + (uint32_t)n) <= (uint32_t)ga[((uint32_t)n) & 3] ? (((uint32_t)p + (uint32_t)ga[((uint32_t)ga[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 3]) & 3]) + ((uint32_t)sizeof(r) | (uint32_t)sizeof(c))) : (uint32_t)r));
                }
                break;
            case 1: ;
                uint16_t s13 = (uint16_t)((uint32_t)sizeof(k));
                s13 = (uint16_t)((uint32_t)s13 + 1U);
                acc += (uint32_t)s13;
                {
                    c = (int8_t)((((uint32_t)(((uint32_t)257U) < (uint32_t)sizeof(r)) - (uint32_t)t) & ((uint32_t)255U)) ? (uint32_t)a : ((uint32_t)sizeof(p) + (uint32_t)a));
                    switch ((((uint32_t)4095U)) & 3U) {
                        case 2: ;
                            uint8_t s14 = (uint8_t)(((uint32_t)k << ((uint32_t)n & 7U)));
                            s14 = (uint8_t)((uint32_t)s14 + 1U);
                            acc += (uint32_t)s14;
                            {
                                const int32_t d = (int32_t)(((uint32_t)a << ((((uint32_t)p << ((uint32_t)a & 7U)) | ((uint32_t)r >> ((uint32_t)t & 7U))) & 7U)));
                            }
                        case 1: ;
                            uint32_t s15 = (uint32_t)((uint32_t)r);
                            s15 = (uint32_t)((uint32_t)s15 + 1U);
                            acc += (uint32_t)s15;
                            {
                                c |= (uint32_t)((((uint32_t)t | (uint32_t)r) & ((uint32_t)3U)));
                            }
                        default: ;
                            b += ((uint32_t)t * ((uint32_t)r + ((uint32_t)ga[((uint32_t)ga[((uint32_t)ga[((uint32_t)sizeof(t)) & 3]) & 3]) & 3] - (uint32_t)n)));
                    }
                    c ^= (((uint32_t)100U) & (uint32_t)a);
                }
                break;
            default: ;
                c = (int8_t)(((uint32_t)5U));
        }
    }
    unsigned char x[4U + ((((uint32_t)x & ((uint32_t)2U))) & 3U)];
    for (uint32_t vi = 0U; vi < 4U; vi++) x[vi] = (unsigned char)(((uint32_t)sizeof(a) << ((uint32_t)j & 7U)));
    x[((uint32_t)(((uint32_t)2U) == ((uint32_t)4095U))) & 3] = (unsigned char)(((uint32_t)t * ((uint32_t)r & (uint32_t)a)) != (((uint32_t)sizeof(a) | f1((uint32_t)b, ((uint32_t)257U), ((uint32_t)1000U))) >> (((uint32_t)sizeof(c) >> (((uint32_t)100U) & 7U)) & 7U)) || ((((uint32_t)ga[(((uint32_t)9U)) & 3] & (uint32_t)t) ^ ((uint32_t)sizeof(p) & (uint32_t)r))) != 0U ? (uint32_t)t : (((uint32_t)sizeof(j) != (uint32_t)n || ((uint32_t)(sizeof(x) / sizeof(x[0]))) != 0U ? (uint32_t)((uint32_t)t > ((uint32_t)255U)) : (((uint32_t)255U) & (uint32_t)sizeof(b))) + (((uint32_t)t + (uint32_t)sizeof(b)) + (uint32_t)sizeof(a))));
    b = (int16_t)((uint32_t)ga[(((uint32_t)c ^ (uint32_t)b)) & 3]);
    uint8_t d[2] = { (uint8_t)((uint32_t)4095U) };
    static TB k = (int16_t)200U;
    {
        uint8_t w16 = 0;
        do {
            w16++;
            for (TA n = 0; n < 4; n++) {
                for (TB q = 0; q < 3; q++) {
                    acc = acc * 31U + (((uint32_t)n >> ((uint32_t)(sizeof(x) / sizeof(x[0])) & 7U)) >= ((uint32_t)sizeof(k) ^ (uint32_t)p) ? ((uint32_t)(((uint32_t)15U) >= (uint32_t)sizeof(p)) + ((uint32_t)(sizeof(d) / sizeof(d[0])) * (uint32_t)(sizeof(ga) / sizeof(ga[0])))) : ((uint32_t)((uint32_t)b != ((uint32_t)9U)) ^ (uint32_t)((uint32_t)sizeof(q) != ((uint32_t)1000U) && ((uint32_t)j) != 0U)));
                    if ((uint32_t)((((uint32_t)1U) & ((uint32_t)17U))) != (uint32_t)sizeof(a) || ((uint32_t)(sizeof(x) / sizeof(x[0]))) != 0U) return ((uint32_t)q + ((((uint32_t)3U) << ((uint32_t)ga[((uint32_t)n) & 3] & 7U)) | (uint32_t)sizeof(a)));
                    {
                        c += ((((uint32_t)n | ((uint32_t)15U)) | (uint32_t)q) | (uint32_t)b);
                        acc = acc * 31U + f1(((uint32_t)sizeof(a) != (uint32_t)sizeof(n) && ((uint32_t)a) != 0U ? (uint32_t)sizeof(b) : (uint32_t)p), ((uint32_t)sizeof(t) - (uint32_t)sizeof(c)), ((uint32_t)7U));
                        (b)--;
                        b += ((uint32_t)7U);
                        c |= ((((uint32_t)(sizeof(ga) / sizeof(ga[0])) == (uint32_t)c ? in1((uint32_t)b) : (uint32_t)d[((uint32_t)ga[((uint32_t)t) & 3]) & 1]) & ((uint32_t)n << (((uint32_t)5U) & 7U))) + (uint32_t)k);
                    }
                }
                c = (int8_t)((((uint32_t)j - ((uint32_t)0U)) - ((uint32_t)sizeof(r) & (uint32_t)sizeof(r))) != (((uint32_t)sizeof(a) & (uint32_t)c) ^ ((uint32_t)j >> ((uint32_t)j & 7U))) && ((((uint32_t)k - (uint32_t)d[((uint32_t)k) & 1]) + ((uint32_t)c + (uint32_t)t))) != 0U ? (uint32_t)(((uint32_t)a & ((uint32_t)17U)) > (uint32_t)((uint32_t)(sizeof(x) / sizeof(x[0])) == (uint32_t)n)) : (((((uint32_t)1000U) - ((uint32_t)9U)) << ((uint32_t)sizeof(k) & 7U)) + (((uint32_t)ga[(((uint32_t)5U)) & 3] - (uint32_t)p) | ((uint32_t)c << (((uint32_t)2U) & 7U)))));
                {
                    extern int16_t t;
                    if ((uint32_t)p != (((uint32_t)n - ((uint32_t)15U)) & (uint32_t)c)) {
                        acc = acc * 31U + ((uint32_t)sizeof(t) | (uint32_t)b);
                        b += (uint32_t)n;
                        struct P a = { (uint8_t)((uint32_t)p), (uint16_t)(((uint32_t)k - ((uint32_t)1U))), (((uint32_t)5U) >> (f0((uint32_t)ga[((uint32_t)d[((uint32_t)c) & 1]) & 3], (uint32_t)sizeof(j)) & 7U)) };
                        c = (int8_t)(((((uint32_t)a.a & (uint32_t)ga[(in4((uint32_t)sizeof(b))) & 3]) << ((uint32_t)((uint32_t)b >= (uint32_t)c) & 7U)) << ((((uint32_t)sizeof(c) * (uint32_t)j) << (((uint32_t)j - (uint32_t)t) & 7U)) & 7U)));
                    } else {
                        c |= ((int32_t)(((uint32_t)257U) ^ (uint32_t)sizeof(j)) < (int32_t)(((uint32_t)9U) ^ (uint32_t)p) ? (((uint32_t)100U) <= (uint32_t)n ? (uint32_t)sizeof(r) : ((uint32_t)sizeof(c) << ((uint32_t)(sizeof(d) / sizeof(d[0])) & 7U))) : (((uint32_t)d[((uint32_t)sizeof(t)) & 1] + (uint32_t)t) ^ (uint32_t)j));
                    }
                    if (((((uint32_t)sizeof(r) | ((uint32_t)5U)) + (((uint32_t)1U) & (uint32_t)(sizeof(d) / sizeof(d[0])))) & ((uint32_t)5U))) {
                        b *= ((((uint32_t)5U) - ((uint32_t)2U)) <= (uint32_t)t ? ((uint32_t)j + (uint32_t)(sizeof(x) / sizeof(x[0]))) : (((uint32_t)sizeof(k) | (uint32_t)sizeof(b)) * ((uint32_t)j & in1((uint32_t)k))));
                        acc = acc * 31U + (uint32_t)d[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 1];
                        c = (int8_t)(((((uint32_t)r + (uint32_t)j) & (in4((uint32_t)ga[(((uint32_t)1U)) & 3]) | ((uint32_t)100U))) | (((uint32_t)sizeof(r) + ((uint32_t)4095U)) >> (((uint32_t)t >= (uint32_t)sizeof(p) ? (uint32_t)ga[(((uint32_t)5U)) & 3] : (uint32_t)sizeof(t)) & 7U))));
                    }
                    c = (int8_t)((uint32_t)r == (uint32_t)j ? (((uint32_t)j * (uint32_t)(sizeof(ga) / sizeof(ga[0]))) > (uint32_t)((uint32_t)a != (uint32_t)d[(f0(((uint32_t)7U), (uint32_t)sizeof(t))) & 1] || ((uint32_t)d[((uint32_t)ga[((uint32_t)b) & 3]) & 1]) != 0U) ? ((uint32_t)j ^ (uint32_t)ga[((uint32_t)r) & 3]) : (((uint32_t)sizeof(t) >> ((uint32_t)k & 7U)) + ((uint32_t)(sizeof(x) / sizeof(x[0])) - ((uint32_t)257U)))) : ((uint32_t)3U));
                }
            }
            uint32_t (*q)(uint32_t) = in4;
            {
                if ((((uint32_t)b | (uint32_t)b) * ((uint32_t)a | (uint32_t)sizeof(c))) == (uint32_t)(((uint32_t)1U) > q((uint32_t)ga[(((uint32_t)255U)) & 3]))) goto I17;
                {
                    char j = (char)(((uint32_t)sizeof(p) != (uint32_t)t || ((uint32_t)c) != 0U ? q((uint32_t)r) : (uint32_t)a));
                    acc += (uint32_t)j;
                    I17: j = (char)(((uint32_t)1000U));
                    d[((uint32_t)ga[(((uint32_t)9U)) & 3]) & 1] -= q((uint32_t)sizeof(b));
                    switch (((uint32_t)((((uint32_t)17U) * ((uint32_t)255U)) != (((uint32_t)255U) >> ((uint32_t)ga[((uint32_t)sizeof(b)) & 3] & 7U)) && (((uint32_t)t >> ((uint32_t)b & 7U))) != 0U)) & 3U) {
                        case 0: ;
                            uint32_t s18 = (uint32_t)((q((uint32_t)a) ^ (uint32_t)c));
                            s18 = (uint32_t)((uint32_t)s18 + 1U);
                            acc += (uint32_t)s18;
                            {
                                j = (char)(((((uint32_t)1U) > (uint32_t)b ? (uint32_t)(f1((uint32_t)(sizeof(ga) / sizeof(ga[0])), ((uint32_t)9U), ((uint32_t)100U)) != (uint32_t)sizeof(n)) : (uint32_t)sizeof(p)) & ((uint32_t)5U)) ? (((uint32_t)b * (uint32_t)n) != ((uint32_t)p * (uint32_t)(sizeof(ga) / sizeof(ga[0]))) || (((uint32_t)c - (uint32_t)sizeof(p))) != 0U ? (((uint32_t)t == ((uint32_t)257U) ? ((uint32_t)3U) : ((uint32_t)257U)) + (uint32_t)(((uint32_t)sizeof(k) & ((uint32_t)17U)))) : ((uint32_t)c & ((uint32_t)j << ((uint32_t)r & 7U)))) : ((((uint32_t)a ^ (uint32_t)p) + (((uint32_t)5U) + (uint32_t)(sizeof(d) / sizeof(d[0])))) | ((uint32_t)t - (((uint32_t)257U) - (uint32_t)n))));
                            }
                            break;
                        case 1: ;
                            TB s19 = (int16_t)((((uint32_t)5U) - f1(((uint32_t)100U), (uint32_t)sizeof(c), ((uint32_t)7U))));
                            s19 = (int16_t)((uint32_t)s19 + 1U);
                            acc += (uint32_t)s19;
                            {
                                struct P a = { (uint8_t)((q(((uint32_t)17U)) * (uint32_t)d[((uint32_t)sizeof(b)) & 1])), (uint16_t)(((uint32_t)(sizeof(ga) / sizeof(ga[0])) << ((uint32_t)t & 7U))), (((uint32_t)4095U) > (uint32_t)sizeof(k) ? (uint32_t)sizeof(k) : (uint32_t)ga[((uint32_t)ga[((uint32_t)sizeof(j)) & 3]) & 3]) };
                                acc = acc * 31U + ((uint32_t)((int32_t)(uint32_t)p < (int32_t)(uint32_t)p) | (((uint32_t)a.b ^ ((uint32_t)2U)) >> (((uint32_t)d[((uint32_t)r) & 1] | (uint32_t)ga[(((uint32_t)7U)) & 3]) & 7U)));
                                k *= ((uint32_t)b <= (uint32_t)((uint32_t)a.a <= (uint32_t)c) ? (uint32_t)a.b : (((uint32_t)4095U) >> (((uint32_t)r ^ (uint32_t)a.a) & 7U)));
                            }
                            break;
                        case 2: ;
                            uint32_t s20 = (uint32_t)((((uint32_t)5U) | q((uint32_t)p)));
                            s20 = (uint32_t)((uint32_t)s20 + 1U);
                            acc += (uint32_t)s20;
                            {
                                ((d[((((uint32_t)15U) - f0(((uint32_t)31U), (uint32_t)a))) & 1])--, j = (char)(((uint32_t)2U)));
                            }
                            break;
                        case 3: ;
                            {
                                k = (int16_t)(((uint32_t)sizeof(t) | ((int32_t)((uint32_t)2U) < (int32_t)((uint32_t)1U) ? (uint32_t)(sizeof(x) / sizeof(x[0])) : ((int32_t)(uint32_t)a < (int32_t)((uint32_t)31U) ? (uint32_t)sizeof(k) : ((uint32_t)15U)))));
                                (c)++;
                                x[((((uint32_t)3U) * (uint32_t)a)) & 3] = (unsigned char)((((uint32_t)c + ((uint32_t)31U)) != ((uint32_t)r >> ((uint32_t)k & 7U)) && (((uint32_t)c ^ (uint32_t)d[((uint32_t)a) & 1])) != 0U ? (((uint32_t)ga[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 3] & (uint32_t)sizeof(j)) << ((((uint32_t)2U) >> ((uint32_t)j & 7U)) & 7U)) : (uint32_t)c));
                            }
                            break;
                        default: ;
                            j = (char)((uint32_t)d[(((uint32_t)0U)) & 1]);
                    }
                    char *c = &j;
                }
            }
        } while (w16 < 2);
    }
    for (uint16_t q = 0; q < 1; q++) {
        int16_t x = (int16_t)((uint32_t)d[(((uint32_t)p ^ ((uint32_t)255U))) & 1]);
        static int16_t a = (int16_t)200U;
        switch ((((((uint32_t)sizeof(k) & (uint32_t)p) + ((uint32_t)sizeof(r) << ((uint32_t)q & 7U))) & (((uint32_t)100U) << (in2(((uint32_t)9U), (uint32_t)q) & 7U)))) & 3U) {
            uint16_t y;
            case 2: ;
                y = (uint16_t)(((uint32_t)sizeof(k) & (uint32_t)q));
                {
                    x += ((((uint32_t)q + (uint32_t)c) & ((uint32_t)n << ((uint32_t)r & 7U))) << ((uint32_t)(((uint32_t)7U) != (uint32_t)t) & 7U));
                }
                break;
            case 1: ;
                y = (uint16_t)((uint32_t)sizeof(b));
                {
                    k -= (uint32_t)sizeof(k);
                    acc = acc * 31U + ((((uint32_t)2U) <= (uint32_t)sizeof(x) ? ((uint32_t)(sizeof(ga) / sizeof(ga[0])) ^ in2((uint32_t)sizeof(j), (uint32_t)sizeof(n))) : ((uint32_t)a & (uint32_t)q)) << ((((uint32_t)p & (uint32_t)k) | (((uint32_t)7U) | (uint32_t)sizeof(c))) & 7U));
                }
                break;
            default: ;
                y = (uint16_t)((uint32_t)((int32_t)(uint32_t)r < (int32_t)(uint32_t)r));
                y |= ((uint32_t)7U);
        }
    }
    {
        d[((((uint32_t)0U) <= (uint32_t)c ? (uint32_t)(sizeof(ga) / sizeof(ga[0])) : (uint32_t)r)) & 1] = (uint8_t)((uint32_t)((int32_t)((uint32_t)(sizeof(x) / sizeof(x[0])) + (uint32_t)p) < (int32_t)(((uint32_t)9U) ^ (uint32_t)sizeof(b))));
        int8_t x[4] = { (int8_t)((uint32_t)9U) };
        k *= (((uint32_t)sizeof(a) + ((int32_t)(uint32_t)n < (int32_t)(uint32_t)j ? (uint32_t)sizeof(b) : ((uint32_t)1U))) - (uint32_t)sizeof(j));
    }
    return acc ^ (((uint32_t)0U) >> (((in1((uint32_t)k) != (uint32_t)a || (((uint32_t)255U)) != 0U ? ((uint32_t)2U) : (uint32_t)k) - (((uint32_t)3U) | (uint32_t)sizeof(b))) & 7U));
}

static uint32_t f3(uint32_t i)
{
    uint32_t acc = 7U;
    {
        {
            uint8_t w21 = 0;
            while (w21 < 1) {
                w21++;
                i += ((((uint32_t)17U) != ((uint32_t)257U) ? (uint32_t)(sizeof(ga) / sizeof(ga[0])) : (uint32_t)(((uint32_t)sizeof(a) & ((uint32_t)1000U)))) >> ((uint32_t)((int32_t)(uint32_t)j < (int32_t)(uint32_t)j) & 7U));
                ++(i);
                acc = acc * 31U + ((uint32_t)x | ((in4((uint32_t)sizeof(r)) * (uint32_t)sizeof(p)) + (uint32_t)a));
                if (((uint32_t)ga[((uint32_t)a) & 3] + ((uint32_t)r & (uint32_t)ga[((uint32_t)a) & 3])) <= (uint32_t)((uint32_t)sizeof(n) == ((uint32_t)1000U))) break;
            }
        }
        switch (((((uint32_t)x + (uint32_t)p) >> (((uint32_t)((uint32_t)j >= (uint32_t)sizeof(p)) >> (((uint32_t)100U) & 7U)) & 7U))) & 3U) {
            TB a;
            case 2: ;
                a = (int16_t)((uint32_t)n);
                {
                    int32_t c = (int32_t)(sizeof(c) + ((in1((uint32_t)t) >> ((uint32_t)r & 7U)) | ((uint32_t)ga[((uint32_t)p) & 3] >> (((uint32_t)17U) & 7U))));
                    int16_t d = (int16_t)(sizeof(d) + ((uint32_t)5U));
                }
                break;
            case 1: ;
                a = (int16_t)(((uint32_t)p - (uint32_t)sizeof(t)));
                {
                    if ((uint32_t)(((uint32_t)31U) <= (uint32_t)x) != ((uint32_t)i << ((((uint32_t)100U) < (uint32_t)j ? (uint32_t)ga[(((uint32_t)1U)) & 3] : (uint32_t)sizeof(a)) & 7U))) {
                        uint32_t *n = &i;
                        int32_t t = (int32_t)((((uint32_t)sizeof(c) | ((uint32_t)p & (uint32_t)i)) - ((uint32_t)((uint32_t)*n != (uint32_t)*n) + ((uint32_t)a <= (uint32_t)*n ? (uint32_t)ga[((uint32_t)sizeof(p)) & 3] : (uint32_t)ga[((uint32_t)a) & 3]))));
                        a &= ((uint32_t)0U);
                    } else {
                        acc = acc * 31U + ((uint32_t)c | (uint32_t)((uint32_t)p > (uint32_t)t));
                        acc = acc * 31U + (uint32_t)sizeof(n);
                        i = (uint32_t)(((int32_t)(((uint32_t)7U) == (uint32_t)c ? (uint32_t)sizeof(t) : (uint32_t)x) < (int32_t)(uint32_t)ga[((uint32_t)ga[(((uint32_t)4095U)) & 3]) & 3] ? ((uint32_t)sizeof(c) | (uint32_t)((uint32_t)ga[((uint32_t)t) & 3] > ((uint32_t)4095U))) : (((uint32_t)sizeof(i) + (uint32_t)ga[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 3]) + ((uint32_t)sizeof(j) - (uint32_t)j))));
                    }
                }
                break;
            case 3: ;
                a = (int16_t)(((uint32_t)(sizeof(ga) / sizeof(ga[0])) & (uint32_t)r));
                {
                    a &= ((uint32_t)p <= ((uint32_t)ga[((uint32_t)ga[((uint32_t)ga[(f2(((uint32_t)1U), (uint32_t)sizeof(r))) & 3]) & 3]) & 3] & (uint32_t)i) ? (((uint32_t)sizeof(c) & ((uint32_t)5U)) ? ((uint32_t)a >> ((uint32_t)p & 7U)) : ((uint32_t)p + (uint32_t)sizeof(p))) : (uint32_t)ga[((uint32_t)ga[((uint32_t)x) & 3]) & 3]);
                    int32_t k[2] = { (int32_t)((uint32_t)15U), (int32_t)((uint32_t)15U) };
                    uint32_t *r = &i;
                }
                break;
            case 0: ;
                a = (int16_t)(((uint32_t)sizeof(c) + (uint32_t)i));
                {
                    acc = acc * 31U + ((uint32_t)((int32_t)(uint32_t)i < (int32_t)((uint32_t)1U)) * ((uint32_t)7U));
                }
                break;
            default: ;
                a = (int16_t)((uint32_t)((uint32_t)j != (uint32_t)j || ((uint32_t)sizeof(j)) != 0U));
                i = (uint32_t)((uint32_t)t <= (uint32_t)((uint32_t)sizeof(x) < (uint32_t)n) ? (((uint32_t)255U) - in2((uint32_t)j, (uint32_t)n)) : (uint32_t)i);
        }
        {
            acc = acc * 31U + (uint32_t)sizeof(r);
            --(i);
            for (TB t = 0; t < 2; t++) {
                uint16_t p[4] = { (uint16_t)((uint32_t)1U), (uint16_t)((uint32_t)255U), (uint16_t)((uint32_t)257U), (uint16_t)((uint32_t)1U) };
                acc = acc * 31U + ((uint32_t)c << (((uint32_t)ga[(f1((uint32_t)sizeof(i), (uint32_t)i, (uint32_t)a)) & 3] ^ (uint32_t)r) & 7U));
                for (TB a = 0; a < 1; a++) {
                    int8_t p = (int8_t)((((uint32_t)ga[((uint32_t)ga[((uint32_t)a) & 3]) & 3] | (uint32_t)i) >= ((uint32_t)ga[(((uint32_t)0U)) & 3] - (uint32_t)c) ? ((uint32_t)n & (uint32_t)sizeof(x)) : (uint32_t)((uint32_t)i <= (uint32_t)sizeof(n))));
                    acc = acc * 31U + ((uint32_t)sizeof(c) + ((uint32_t)15U));
                    p &= ((uint32_t)c ^ ((uint32_t)x ^ (uint32_t)(((uint32_t)sizeof(r) & ((uint32_t)31U)))));
                }
            }
            uint8_t x[4U + ((in1((uint32_t)i)) & 3U)];
            for (uint32_t vi = 0U; vi < 4U; vi++) x[vi] = (uint8_t)((((uint32_t)2U) != (uint32_t)p && ((uint32_t)j) != 0U ? (uint32_t)ga[((uint32_t)p) & 3] : (uint32_t)sizeof(t)));
        }
        TB r[4U + (((uint32_t)sizeof(i)) & 3U)];
        for (uint32_t vi = 0U; vi < 4U; vi++) r[vi] = (int16_t)(((uint32_t)sizeof(n) & (uint32_t)a));
        i = (uint32_t)((uint32_t)((int32_t)((uint32_t)9U) < (int32_t)(uint32_t)sizeof(t)) != (uint32_t)x || (((uint32_t)sizeof(n) ^ ((uint32_t)(sizeof(ga) / sizeof(ga[0])) >= (uint32_t)a ? ((uint32_t)255U) : (uint32_t)p))) != 0U ? (uint32_t)n : ((uint32_t)9U));
    }
    {
        i <<= 1;
        ((i)--, i = (uint32_t)(((((uint32_t)3U) < ((uint32_t)257U) ? ((uint32_t)j >> ((uint32_t)t & 7U)) : ((uint32_t)257U)) + ((uint32_t)(((uint32_t)7U) > ((uint32_t)3U)) * ((uint32_t)t << ((uint32_t)x & 7U))))));
        acc = acc * 31U + ((uint32_t)(sizeof(ga) / sizeof(ga[0])) << (((uint32_t)((int32_t)(uint32_t)sizeof(i) < (int32_t)(uint32_t)i) * ((uint32_t)sizeof(c) << (((uint32_t)3U) & 7U))) & 7U));
        i ^= ((uint32_t)a & (((uint32_t)1U) == (uint32_t)sizeof(a) ? (uint32_t)ga[((uint32_t)ga[((uint32_t)ga[((uint32_t)sizeof(r)) & 3]) & 3]) & 3] : ((uint32_t)p ^ (uint32_t)ga[((uint32_t)ga[((uint32_t)x) & 3]) & 3])));
    }
    extern uint32_t p;
    switch (((uint32_t)ga[((f2(((uint32_t)100U), (uint32_t)(sizeof(ga) / sizeof(ga[0]))) ^ (uint32_t)i)) & 3]) & 3U) {
        uint32_t x;
        case 0: ;
            x = (uint32_t)((in2((uint32_t)ga[(((uint32_t)4095U)) & 3], (uint32_t)r) >> (((uint32_t)0U) & 7U)));
            TB s22 = (int16_t)((uint32_t)r);
            s22 = (int16_t)((uint32_t)s22 + 1U);
            acc += (uint32_t)s22;
            {
                int32_t b = (int32_t)(((uint32_t)257U));
                i >>= 3;
                ((i)++, i = (uint32_t)((uint32_t)a));
            }
            break;
        case 3: ;
            x = (uint32_t)((uint32_t)(((uint32_t)a & ((uint32_t)1U))));
            char s23 = (char)((uint32_t)ga[((uint32_t)sizeof(n)) & 3]);
            s23 = (char)((uint32_t)s23 + 1U);
            acc += (uint32_t)s23;
            {
                register int32_t r = (int32_t)(((uint32_t)((int32_t)(uint32_t)sizeof(n) < (int32_t)((uint32_t)5U)) - (((uint32_t)sizeof(n) != (uint32_t)ga[((uint32_t)p) & 3] && ((uint32_t)ga[((uint32_t)ga[(((uint32_t)3U)) & 3]) & 3]) != 0U ? (uint32_t)a : (uint32_t)c) & (f1((uint32_t)a, (uint32_t)sizeof(j), (uint32_t)ga[(((uint32_t)9U)) & 3]) - ((uint32_t)15U)))));
            }
            break;
        case 1: ;
            x = (uint32_t)(((uint32_t)c | (uint32_t)sizeof(t)));
            TB s24 = (int16_t)(((int32_t)in2((uint32_t)r, (uint32_t)ga[(((uint32_t)2U)) & 3]) < (int32_t)((uint32_t)257U) ? (uint32_t)sizeof(p) : (uint32_t)sizeof(j)));
            s24 = (int16_t)((uint32_t)s24 + 1U);
            acc += (uint32_t)s24;
            {
                i |= (((uint32_t)((int32_t)(uint32_t)sizeof(i) < (int32_t)(uint32_t)sizeof(j)) * (uint32_t)(sizeof(ga) / sizeof(ga[0]))) + ((((uint32_t)1000U) << ((uint32_t)j & 7U)) * (uint32_t)(((uint32_t)31U) != (uint32_t)j || (((uint32_t)4095U)) != 0U)));
                --(i);
            }
            break;
        default: ;
            x = (uint32_t)(((uint32_t)ga[((uint32_t)sizeof(p)) & 3] ^ (uint32_t)ga[((uint32_t)sizeof(a)) & 3]));
            (i)--;
    }
    b_u32(&i, (uint32_t)sizeof(j));
    ((i)--, i = (uint32_t)(((uint32_t)((uint32_t)j != f0((uint32_t)sizeof(c), (uint32_t)i)) << ((((uint32_t)r > (uint32_t)sizeof(r) ? ((uint32_t)1000U) : (uint32_t)a) - ((uint32_t)i == (uint32_t)sizeof(r) ? (uint32_t)ga[(((uint32_t)5U)) & 3] : ((uint32_t)257U))) & 7U))));
    return acc ^ (uint32_t)sizeof(a);
}

static uint32_t f4(uint16_t b, int8_t k)
{
    uint32_t acc = 73U;
    b_s8(&k, (uint32_t)((int32_t)in2((uint32_t)(sizeof(ga) / sizeof(ga[0])), (uint32_t)n) < (int32_t)((uint32_t)100U)));
    {
        if ((((uint32_t)c * (uint32_t)(sizeof(ga) / sizeof(ga[0]))) >> (((uint32_t)ga[((uint32_t)c) & 3] - (uint32_t)x) & 7U)) != ((uint32_t)p ^ (uint32_t)r)) goto I26;
        {
            TB c = (int16_t)((uint32_t)x);
            acc += (uint32_t)c;
            I26: c = (int16_t)(((uint32_t)0U));
            b = (uint16_t)((int32_t)(uint32_t)((uint32_t)ga[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 3] != (uint32_t)c || ((uint32_t)sizeof(j)) != 0U) < (int32_t)((uint32_t)2U) ? (((int32_t)f1(((uint32_t)5U), (uint32_t)sizeof(n), (uint32_t)(sizeof(ga) / sizeof(ga[0]))) < (int32_t)(uint32_t)ga[(((uint32_t)2U)) & 3] ? (uint32_t)(sizeof(ga) / sizeof(ga[0])) : ((uint32_t)ga[((uint32_t)t) & 3] >> ((uint32_t)sizeof(b) & 7U))) - ((uint32_t)sizeof(x) >> ((uint32_t)(((uint32_t)257U) > (uint32_t)n) & 7U))) : ((uint32_t)15U));
        }
        ((k)++, b = (uint16_t)((uint32_t)(sizeof(ga) / sizeof(ga[0]))));
        if ((uint32_t)sizeof(t) == (uint32_t)ga[((uint32_t)n) & 3]) goto L25;
        {
            k += ((uint32_t)k | (((uint32_t)t & (uint32_t)c) << (((uint32_t)ga[((uint32_t)c) & 3] & ((uint32_t)1000U)) & 7U)));
            {
                uint8_t w27 = 0;
                do {
                    w27++;
                    unsigned char t[4] = { (unsigned char)((uint32_t)5U), (unsigned char)((uint32_t)5U), (unsigned char)((uint32_t)257U), (unsigned char)((uint32_t)5U) };
                } while (w27 < 1);
            }
        }
        b += (((((uint32_t)255U) * (uint32_t)x) & ((uint32_t)7U)) ? (uint32_t)sizeof(a) : (uint32_t)(((uint32_t)n & ((uint32_t)257U))));
    }
    L25: ;
    ((k)--, k = (int8_t)(((uint32_t)((in1(((uint32_t)2U)) & ((uint32_t)1U))) & (((uint32_t)n << ((uint32_t)b & 7U)) | ((uint32_t)sizeof(n) != ((uint32_t)9U) && ((uint32_t)j) != 0U ? ((uint32_t)0U) : (uint32_t)b)))));
    return acc ^ (uint32_t)(((uint32_t)ga[((uint32_t)p) & 3] & (uint32_t)sizeof(r)) == (uint32_t)a);
}

static uint32_t f5(TA t)
{
    uint32_t acc = 54U;
    --(t);
    struct P x = { (uint8_t)(((uint32_t)sizeof(t) - (uint32_t)sizeof(t))), (uint16_t)(((uint32_t)r == (uint32_t)j ? (uint32_t)sizeof(j) : f3((uint32_t)a))), (uint32_t)((uint32_t)n != (uint32_t)p && (((uint32_t)1000U)) != 0U) };
    acc = acc * 31U + (((uint32_t)ga[((uint32_t)x.a) & 3] << ((uint32_t)n & 7U)) | (((uint32_t)x.a & f2((uint32_t)p, ((uint32_t)2U))) * (uint32_t)((uint32_t)x.b != ((uint32_t)15U) && ((uint32_t)ga[((uint32_t)x.b) & 3]) != 0U)));
    t = (uint8_t)((uint32_t)((uint32_t)j >= (uint32_t)n) < (uint32_t)x.c ? ((uint32_t)ga[((uint32_t)sizeof(r)) & 3] >> ((((uint32_t)j == (uint32_t)x.b ? ((uint32_t)2U) : (uint32_t)j) | ((uint32_t)n & (uint32_t)c)) & 7U)) : (uint32_t)x.c);
    for (uint16_t r = 0; r < 2; r++) {
        x.b = (uint16_t)((uint32_t)r);
        t = (uint8_t)((uint32_t)ga[(((uint32_t)x.c | (uint32_t)r)) & 3]);
        acc = acc * 31U + (((uint32_t)sizeof(a) << ((in4((uint32_t)x.b) * (uint32_t)x.b) & 7U)) | ((uint32_t)((uint32_t)a != ((uint32_t)0U) && ((uint32_t)a) != 0U) * (((uint32_t)1000U) & (uint32_t)sizeof(r))));
        acc = acc * 31U + (uint32_t)a;
    }
    t *= (uint32_t)sizeof(n);
    if ((uint32_t)a != (((uint32_t)100U) ^ ((uint32_t)x.a * (uint32_t)sizeof(j))) && (((f3((uint32_t)sizeof(p)) | ((uint32_t)9U)) >> ((uint32_t)x.a & 7U))) != 0U) {
        int16_t k = (int16_t)(((((uint32_t)ga[((uint32_t)n) & 3] - (uint32_t)p) | (((uint32_t)257U) * (uint32_t)x.b)) << ((uint32_t)n & 7U)));
    }
    {
        uint8_t w28 = 0;
        do {
            w28++;
            acc = acc * 31U + ((uint32_t)sizeof(n) ^ ((uint32_t)5U));
            static uint16_t y = (uint16_t)0U;
            y = (uint16_t)(((((int32_t)((uint32_t)3U) < (int32_t)(uint32_t)sizeof(p) ? ((uint32_t)255U) : (uint32_t)sizeof(j)) << (((int32_t)(uint32_t)p < (int32_t)f1((uint32_t)ga[((uint32_t)ga[((uint32_t)j) & 3]) & 3], (uint32_t)t, (uint32_t)ga[((uint32_t)x.a) & 3]) ? (uint32_t)a : (uint32_t)c) & 7U)) & ((uint32_t)2U)) ? (((uint32_t)j & ((uint32_t)n ^ (uint32_t)x.a)) ^ (uint32_t)x.b) : (((uint32_t)t ^ ((uint32_t)x.b & (uint32_t)j)) << ((uint32_t)x.c & 7U)));
        } while (w28 < 1);
    }
    return acc ^ ((uint32_t)r | (uint32_t)x.b);
}

static uint32_t f6(TA i)
{
    uint32_t acc = 42U;
    i *= (uint32_t)(sizeof(ga) / sizeof(ga[0]));
    --(i);
    {
        uint8_t w29 = 0;
        while (w29 < 1) {
            w29++;
            if ((uint32_t)p != (uint32_t)sizeof(i)) {
                i <<= 3;
                ((i)++, i = (uint8_t)(((uint32_t)c ^ ((uint32_t)2U))));
                {
                    uint8_t w30 = 0;
                    while (w30 < 2) {
                        w30++;
                        if ((uint32_t)((((uint32_t)1000U) & ((uint32_t)17U))) < (uint32_t)((int32_t)(uint32_t)r < (int32_t)(uint32_t)t)) continue;
                        static char i = (char)0U;
                    }
                }
            }
            if ((((uint32_t)r >> ((uint32_t)j & 7U)) ^ ((uint32_t)sizeof(a) + (uint32_t)sizeof(x))) <= ((uint32_t)((uint32_t)ga[((uint32_t)ga[((uint32_t)p) & 3]) & 3] < (uint32_t)x) + (f1(((uint32_t)17U), (uint32_t)c, (uint32_t)sizeof(a)) - (uint32_t)j))) break;
        }
    }
    (i)++;
    {
        (i)++;
        if ((uint32_t)ga[(((uint32_t)1U)) & 3] == (((int32_t)(uint32_t)sizeof(r) < (int32_t)(uint32_t)ga[((uint32_t)j) & 3] ? (uint32_t)sizeof(r) : (uint32_t)j) << (((uint32_t)x | (uint32_t)c) & 7U))) {
            i = (uint8_t)((((uint32_t)a << ((uint32_t)sizeof(a) & 7U)) + ((uint32_t)sizeof(c) + in4((uint32_t)(sizeof(ga) / sizeof(ga[0]))))) > ((uint32_t)ga[((uint32_t)j) & 3] ^ (uint32_t)((uint32_t)sizeof(n) != (uint32_t)ga[(((uint32_t)4095U)) & 3] && ((uint32_t)p) != 0U)) ? (((uint32_t)i + (uint32_t)sizeof(n)) * ((uint32_t)sizeof(n) >= (uint32_t)a ? ((uint32_t)ga[(((uint32_t)31U)) & 3] ^ (uint32_t)n) : ((uint32_t)t | (uint32_t)(sizeof(ga) / sizeof(ga[0]))))) : (uint32_t)j);
        } else {
            struct P i = { (uint8_t)(((uint32_t)sizeof(t) & (uint32_t)ga[((uint32_t)r) & 3])), (uint16_t)(((uint32_t)ga[((uint32_t)r) & 3] << ((uint32_t)sizeof(j) & 7U))), ((uint32_t)sizeof(c) * ((uint32_t)5U)) };
            i.a = (uint8_t)((uint32_t)i.b);
            unsigned char x = (unsigned char)(((uint32_t)((int32_t)((uint32_t)5U) < (int32_t)(uint32_t)i.a) - (((uint32_t)n * (uint32_t)ga[((uint32_t)a) & 3]) - ((uint32_t)100U))));
        }
    }
    i >>= 3;
    struct P b = { (uint8_t)((uint32_t)sizeof(t)), (uint16_t)(((uint32_t)n * (uint32_t)sizeof(i))), ((uint32_t)sizeof(i) + (uint32_t)ga[((uint32_t)p) & 3]) };
    return acc ^ ((((uint32_t)sizeof(a) >> (((uint32_t)15U) & 7U)) << (((uint32_t)r | (uint32_t)x) & 7U)) << ((((uint32_t)b.a & (uint32_t)n) << ((in4((uint32_t)b.c) * ((uint32_t)3U)) & 7U)) & 7U));
}

static uint32_t f7(void)
{
    uint32_t acc = 53U;
    uint16_t z[2] = { (uint16_t)((uint32_t)17U) };
    uint32_t (*k)(uint32_t) = in4;
    return acc ^ ((uint32_t)((uint32_t)(sizeof(z) / sizeof(z[0])) == (uint32_t)ga[((uint32_t)a) & 3]) - (((uint32_t)z[(((uint32_t)257U)) & 1] & (uint32_t)r) * ((uint32_t)sizeof(p) << ((uint32_t)j & 7U))));
}

static uint32_t f8(uint8_t q)
{
    uint32_t acc = 15U;
    acc = acc * 31U + ((((uint32_t)c ^ (uint32_t)sizeof(t)) | (uint32_t)(sizeof(ga) / sizeof(ga[0]))) * (uint32_t)sizeof(q));
    q |= (uint32_t)q;
    q = (uint8_t)(((uint32_t)3U));
    q -= (uint32_t)sizeof(x);
    return acc ^ in2(((uint32_t)sizeof(p) << ((uint32_t)n & 7U)), ((uint32_t)ga[((uint32_t)t) & 3] | ((uint32_t)2U)));
}

int main(void)
{
    uint32_t k;
    for (k = 0U; k < 3U; k++) {
        pr(f0(k * 5U + 168U, k * 9U + 146U));
        pr(f1(k * 6U + 88U, k * 4U + 80U, k * 8U + 187U));
        pr(f2(k * 3U + 122U, k * 3U + 172U));
        pr(f3(k * 7U + 170U));
        pr(f4(k * 3U + 192U, k * 2U + 27U));
        pr(f5(k * 9U + 55U));
        pr(f6(k * 8U + 190U));
        pr(f7());
        pr(f8(k * 1U + 117U));
        pr(rc1(k + 2U) + rc2(k + 1U, 3));
        pr(in1(k) + in2(k, 5U) + in3((uint8_t)k) + in4(k));
    }
    pr((uint32_t)r);
    pr((uint32_t)j);
    pr((uint32_t)x);
    pr((uint32_t)c);
    pr((uint32_t)p);
    pr((uint32_t)n);
    pr((uint32_t)t);
    pr((uint32_t)a);
    pr(ga[0] + ga[1] + ga[2] + ga[3]);
    pr(gp.a + gp.b + gp.c);
    return 0;
}
