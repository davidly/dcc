#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>

typedef uint8_t TA;
typedef int16_t TB;
struct P { uint8_t a; uint16_t b; uint32_t c; };
uint32_t gh;
int16_t z = (int16_t)200u;
uint32_t p = (uint32_t)1u;
uint8_t n = (uint8_t)0u;
char q = (char)1u;
int16_t y = (int16_t)0u;
uint32_t a = (uint32_t)77u;
int16_t d = (int16_t)1u;
uint32_t r = (uint32_t)77u;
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

static uint32_t f0(uint16_t j, TB a, char b)
{
    uint32_t acc = 78U;
    acc = acc * 31U + (((uint32_t)a < (uint32_t)sizeof(b) ? ((uint32_t)q | (uint32_t)sizeof(p)) : (uint32_t)z) - (uint32_t)((uint32_t)p != (uint32_t)sizeof(y) && ((uint32_t)sizeof(j)) != 0U));
    for (uint16_t r = 0; r < 2; r++) {
        acc = acc * 31U + (uint32_t)sizeof(n);
        j = (uint16_t)((uint32_t)((((uint32_t)y * ((uint32_t)5U)) & ((uint32_t)255U))));
        a |= (uint32_t)sizeof(b);
    }
    {
        a -= ((uint32_t)((uint32_t)sizeof(r) != (uint32_t)y) | (uint32_t)n);
        if ((uint32_t)d > (uint32_t)sizeof(d)) goto L1;
        {
            TB q = (int16_t)(sizeof(q) + (uint32_t)r);
            if ((uint32_t)((uint32_t)sizeof(a) != ((uint32_t)3U) && (((uint32_t)255U)) != 0U) == (uint32_t)ga[((uint32_t)sizeof(a)) & 3]) {
                if (((in2((uint32_t)sizeof(z), (uint32_t)sizeof(n)) << ((uint32_t)sizeof(d) & 7U)) | (uint32_t)a) != (uint32_t)p) goto I2;
                {
                    TB z = (int16_t)(((uint32_t)q | (uint32_t)y));
                    acc += (uint32_t)z;
                    I2: z = (int16_t)(((uint32_t)0U));
                    int32_t t[4U + (((uint32_t)((uint32_t)z > (uint32_t)a)) & 3U)];
                    for (uint32_t vi = 0U; vi < 4U; vi++) t[vi] = (int32_t)(((uint32_t)sizeof(z) * (uint32_t)b));
                    {
                        q = (int16_t)(((uint32_t)z * (uint32_t)((uint32_t)n <= (uint32_t)sizeof(z))) != ((uint32_t)sizeof(z) ^ ((uint32_t)y + ((uint32_t)7U))) ? (uint32_t)(in2(((uint32_t)9U), (uint32_t)j) == ((uint32_t)ga[((uint32_t)ga[((uint32_t)j) & 3]) & 3] - (uint32_t)b)) : (uint32_t)b);
                        j *= ((uint32_t)17U);
                        TB d = (int16_t)(((uint32_t)b < (uint32_t)sizeof(y) ? (((uint32_t)p + (uint32_t)j) << ((uint32_t)p & 7U)) : (((uint32_t)j & (uint32_t)q) ^ ((uint32_t)z & (uint32_t)sizeof(b)))));
                    }
                }
                j = (uint16_t)((uint32_t)((uint32_t)sizeof(p) != (uint32_t)p || ((uint32_t)ga[(((uint32_t)9U)) & 3]) != 0U) <= ((uint32_t)q | ((uint32_t)b ^ (uint32_t)n)) ? (((uint32_t)ga[((uint32_t)ga[((uint32_t)sizeof(p)) & 3]) & 3] + (uint32_t)ga[(((uint32_t)15U)) & 3]) == (((uint32_t)15U) + (uint32_t)y) ? ((uint32_t)p * (in2((uint32_t)a, (uint32_t)z) > (uint32_t)r ? (uint32_t)a : (uint32_t)sizeof(z))) : ((int32_t)((uint32_t)257U) < (int32_t)(uint32_t)z ? ((uint32_t)ga[((uint32_t)p) & 3] << ((uint32_t)sizeof(n) & 7U)) : ((uint32_t)q & (uint32_t)sizeof(n)))) : ((((uint32_t)sizeof(b) << ((uint32_t)sizeof(n) & 7U)) & ((uint32_t)2U)) ? (((uint32_t)15U) << (((uint32_t)9U) & 7U)) : ((uint32_t)1U)));
                a *= (((uint32_t)(in1((uint32_t)sizeof(q)) < (uint32_t)sizeof(y)) | (((uint32_t)17U) - (uint32_t)sizeof(d))) * (((uint32_t)j & ((uint32_t)1000U)) - ((uint32_t)n << (((uint32_t)0U) & 7U))));
                unsigned char p = (unsigned char)((uint32_t)ga[((uint32_t)q) & 3]);
            }
            acc = acc * 31U + (uint32_t)ga[((uint32_t)d) & 3];
            j = (uint16_t)((((uint32_t)j | (uint32_t)p) & ((uint32_t)100U)) ? ((((uint32_t)7U) << (((uint32_t)ga[((uint32_t)sizeof(p)) & 3] | ((uint32_t)3U)) & 7U)) ^ (uint32_t)ga[((uint32_t)sizeof(y)) & 3]) : (uint32_t)sizeof(b));
        }
        TA b = (uint8_t)(((((uint32_t)sizeof(q) << (((uint32_t)2U) & 7U)) - (((uint32_t)4095U) + (uint32_t)y)) ^ ((uint32_t)15U)));
        for (int8_t b = 0; b < 2; b++) {
            const int16_t k = (int16_t)(((uint32_t)((uint32_t)n != (uint32_t)r && ((uint32_t)a) != 0U) | (((uint32_t)sizeof(b) & (uint32_t)p) ^ (uint32_t)q)));
            switch (((((uint32_t)k * ((uint32_t)j * ((uint32_t)17U))) | (uint32_t)((uint32_t)a != (uint32_t)sizeof(b) && ((uint32_t)sizeof(y)) != 0U))) & 3U) {
                case 1: ;
                    {
                        for (uint16_t a = 0; a < 3; a++) {
                            (j)--;
                            j = (uint16_t)((((uint32_t)k * (uint32_t)ga[(in2((uint32_t)sizeof(q), ((uint32_t)255U))) & 3]) ^ ((uint32_t)k >= (uint32_t)sizeof(a) ? (uint32_t)sizeof(d) : (uint32_t)sizeof(p))) < (((uint32_t)n >> ((uint32_t)b & 7U)) ^ (uint32_t)ga[(((uint32_t)31U)) & 3]) ? ((((uint32_t)(sizeof(ga) / sizeof(ga[0])) << ((uint32_t)k & 7U)) & (((uint32_t)15U) & (uint32_t)p)) ^ (((uint32_t)a | ((uint32_t)7U)) | (uint32_t)sizeof(j))) : (uint32_t)((uint32_t)d != (uint32_t)sizeof(q) && ((uint32_t)sizeof(a)) != 0U));
                            j = (uint16_t)(((uint32_t)sizeof(d) >> ((((uint32_t)1U) & (uint32_t)sizeof(b)) & 7U)));
                        }
                        for (TB y = 0; y < 2; y++) {
                            uint16_t p = (uint16_t)(((uint32_t)((int32_t)((uint32_t)3U) < (int32_t)((uint32_t)31U)) - ((uint32_t)4095U)));
                            a = (int16_t)((uint32_t)p >= (((uint32_t)j * (uint32_t)p) | ((uint32_t)sizeof(a) != (uint32_t)sizeof(d) || ((uint32_t)ga[(((uint32_t)15U)) & 3]) != 0U ? (uint32_t)sizeof(a) : ((uint32_t)31U))) ? ((((uint32_t)n * (uint32_t)y) | (((uint32_t)255U) >> ((uint32_t)k & 7U))) * (uint32_t)sizeof(b)) : (uint32_t)((((uint32_t)4095U) & ((uint32_t)255U))));
                        }
                        {
                            a = (int16_t)((uint32_t)(((uint32_t)(sizeof(ga) / sizeof(ga[0])) | (uint32_t)y) < (uint32_t)sizeof(p)));
                            if ((int32_t)((((uint32_t)31U) ^ (uint32_t)sizeof(k)) - ((uint32_t)4095U)) < (int32_t)(uint32_t)sizeof(k)) goto L3;
                            {
                                a &= in4(((uint32_t)5U));
                                acc = acc * 31U + ((((uint32_t)p * (uint32_t)sizeof(n)) - ((uint32_t)sizeof(k) & (uint32_t)ga[((uint32_t)sizeof(n)) & 3])) * (uint32_t)(((uint32_t)4095U) != (uint32_t)b || ((uint32_t)ga[((uint32_t)j) & 3]) != 0U));
                                ++(a);
                                ++(j);
                                (j)--;
                            }
                            j |= (((uint32_t)j & (uint32_t)((uint32_t)z >= ((uint32_t)15U))) * ((uint32_t)(((uint32_t)n & ((uint32_t)3U))) ^ (((uint32_t)1U) - (uint32_t)a)));
                        }
                        L3: ;
                    }
                case 2: ;
                    unsigned char s4 = (unsigned char)(((uint32_t)a - (uint32_t)sizeof(a)));
                    s4 = (unsigned char)((uint32_t)s4 + 1U);
                    acc += (uint32_t)s4;
                    {
                        if ((((uint32_t)ga[((uint32_t)ga[((uint32_t)k) & 3]) & 3] + (uint32_t)q) ^ (uint32_t)k) == in1((uint32_t)ga[((uint32_t)z) & 3])) {
                            j <<= 1;
                        }
                        acc = acc * 31U + (uint32_t)r;
                    }
                    break;
                case 3: ;
                    {
                        a = (int16_t)(((uint32_t)((((uint32_t)255U) & ((uint32_t)3U))) + (((uint32_t)ga[((uint32_t)sizeof(n)) & 3] >> ((uint32_t)(sizeof(ga) / sizeof(ga[0])) & 7U)) >> ((uint32_t)(in1((uint32_t)ga[((uint32_t)sizeof(r)) & 3]) != (uint32_t)sizeof(j) || (((uint32_t)1U)) != 0U) & 7U))));
                        acc = acc * 31U + ((((uint32_t)sizeof(z) - in4(((uint32_t)255U))) | (uint32_t)ga[((uint32_t)sizeof(y)) & 3]) + ((uint32_t)9U));
                    }
                    break;
                case 0: ;
                    {
                        for (char c = 0; c < 2; c++) {
                            j = (uint16_t)(((uint32_t)1000U) <= ((uint32_t)(((uint32_t)b & ((uint32_t)3U))) & (((uint32_t)255U) * (uint32_t)b)) ? ((((uint32_t)sizeof(k) << (((uint32_t)0U) & 7U)) & (uint32_t)((uint32_t)sizeof(r) < (uint32_t)k)) * ((((uint32_t)255U) & ((uint32_t)100U)) ? ((uint32_t)q ^ (uint32_t)r) : (uint32_t)y)) : ((((uint32_t)5U) & (uint32_t)(((uint32_t)k & ((uint32_t)15U)))) - (((uint32_t)2U) <= (uint32_t)sizeof(n) ? (uint32_t)((uint32_t)j > (uint32_t)a) : (uint32_t)((uint32_t)sizeof(b) >= (uint32_t)sizeof(j)))));
                            j = (uint16_t)(((((uint32_t)sizeof(a) * in4((uint32_t)a)) << ((((uint32_t)255U) != (uint32_t)sizeof(p) && ((uint32_t)sizeof(c)) != 0U ? ((uint32_t)5U) : (uint32_t)j) & 7U)) << ((uint32_t)n & 7U)));
                        }
                        j = (uint16_t)((((((uint32_t)1U) == (uint32_t)ga[((uint32_t)d) & 3] ? (uint32_t)sizeof(a) : (uint32_t)y) ^ ((uint32_t)ga[((uint32_t)sizeof(r)) & 3] * ((uint32_t)31U))) & ((uint32_t)0U)) ? ((uint32_t)((uint32_t)ga[((uint32_t)p) & 3] >= (uint32_t)z) >> (((uint32_t)p & (((uint32_t)31U) >> ((uint32_t)d & 7U))) & 7U)) : (((uint32_t)ga[((uint32_t)z) & 3] >= ((uint32_t)15U) ? (uint32_t)y : ((uint32_t)sizeof(r) - (uint32_t)r)) * (uint32_t)sizeof(n)));
                    }
                    break;
                default: ;
                    j = (uint16_t)((uint32_t)r);
            }
            switch ((((((uint32_t)sizeof(p) | in4((uint32_t)p)) * ((uint32_t)1U)) - (((uint32_t)y * (uint32_t)p) << ((uint32_t)ga[((uint32_t)sizeof(k)) & 3] & 7U)))) & 3U) {
                TA y;
                case 0: ;
                    y = (uint8_t)((uint32_t)d);
                    {
                        --(y);
                    }
                case 1: ;
                    y = (uint8_t)(((uint32_t)sizeof(n) + (uint32_t)q));
                    int32_t s5 = (int32_t)((uint32_t)((int32_t)((uint32_t)17U) < (int32_t)((uint32_t)2U)));
                    s5 = (int32_t)((uint32_t)s5 + 1U);
                    acc += (uint32_t)s5;
                    {
                        {
                            j <<= 0;
                            j ^= ((((uint32_t)sizeof(q) & (uint32_t)sizeof(z)) << (((uint32_t)2U) & 7U)) ^ ((uint32_t)5U));
                            unsigned char n = (unsigned char)(((uint32_t)0U));
                        }
                        switch (((uint32_t)((int32_t)((uint32_t)sizeof(z) * (uint32_t)sizeof(d)) < (int32_t)(uint32_t)ga[((uint32_t)ga[((uint32_t)y) & 3]) & 3])) & 3U) {
                            case 2: ;
                                {
                                    y = (uint8_t)((uint32_t)sizeof(q));
                                    register TA y = (uint8_t)((((uint32_t)ga[((uint32_t)sizeof(a)) & 3] > (uint32_t)ga[((uint32_t)sizeof(r)) & 3] ? ((uint32_t)sizeof(b) == ((uint32_t)0U) ? in2((uint32_t)sizeof(n), ((uint32_t)7U)) : (uint32_t)r) : ((uint32_t)sizeof(z) + (uint32_t)r)) | ((uint32_t)sizeof(p) != ((uint32_t)1000U) ? ((uint32_t)p << (((uint32_t)9U) & 7U)) : (uint32_t)z)));
                                }
                            case 3: ;
                                TA s6 = (uint8_t)(((uint32_t)15U));
                                s6 = (uint8_t)((uint32_t)s6 + 1U);
                                acc += (uint32_t)s6;
                                {
                                    acc = acc * 31U + (((uint32_t)(sizeof(ga) / sizeof(ga[0])) < (uint32_t)sizeof(r) ? ((uint32_t)ga[((uint32_t)ga[((uint32_t)ga[((uint32_t)q) & 3]) & 3]) & 3] ^ (uint32_t)r) : ((uint32_t)ga[((uint32_t)ga[((uint32_t)q) & 3]) & 3] - (uint32_t)j)) >> (((((uint32_t)15U) >> ((uint32_t)ga[((uint32_t)y) & 3] & 7U)) | (((uint32_t)7U) - (uint32_t)z)) & 7U));
                                    acc = acc * 31U + (uint32_t)r;
                                    a = (int16_t)((uint32_t)a);
                                }
                        }
                    }
                    break;
                case 2: ;
                    y = (uint8_t)(((uint32_t)sizeof(d) * ((uint32_t)1000U)));
                    {
                        acc = acc * 31U + (((uint32_t)n >> (in4(((uint32_t)1000U)) & 7U)) >> ((((uint32_t)y + (uint32_t)r) << (((uint32_t)sizeof(r) | ((uint32_t)7U)) & 7U)) & 7U));
                        acc = acc * 31U + (uint32_t)sizeof(p);
                        for (TA y = 0; y < 3; y++) {
                            a = (int16_t)(((uint32_t)sizeof(k) | ((uint32_t)k - (uint32_t)sizeof(k))) >= ((uint32_t)y & ((uint32_t)z | (uint32_t)p)) ? ((((uint32_t)sizeof(b) * (uint32_t)ga[(in1((uint32_t)sizeof(n))) & 3]) + (((uint32_t)100U) >> ((uint32_t)sizeof(j) & 7U))) >> (((uint32_t)sizeof(a) != (uint32_t)sizeof(d) || ((uint32_t)(sizeof(ga) / sizeof(ga[0]))) != 0U ? ((uint32_t)r | (uint32_t)y) : (uint32_t)sizeof(a)) & 7U)) : (uint32_t)q);
                            j = (uint16_t)((uint32_t)((((uint32_t)1U) - in2((uint32_t)sizeof(z), (uint32_t)q)) != ((uint32_t)z << (((uint32_t)3U) & 7U))));
                        }
                    }
                case 3: ;
                    y = (uint8_t)((uint32_t)z);
                    unsigned char s7 = (unsigned char)(((uint32_t)sizeof(a) ^ (uint32_t)ga[((uint32_t)j) & 3]));
                    s7 = (unsigned char)((uint32_t)s7 + 1U);
                    acc += (uint32_t)s7;
                    {
                        struct P d = { (uint8_t)((uint32_t)y), (uint16_t)(((uint32_t)y | ((uint32_t)15U))), ((uint32_t)sizeof(a) - in2((uint32_t)k, ((uint32_t)2U))) };
                        acc = acc * 31U + (((uint32_t)j < in4((uint32_t)d.c) ? (uint32_t)d.c : ((uint32_t)d.c + (uint32_t)d.a)) + ((((uint32_t)0U) | (uint32_t)k) ^ (uint32_t)p));
                    }
                    break;
                default: ;
                    y = (uint8_t)(in2(((uint32_t)2U), (uint32_t)j));
                    a |= ((uint32_t)((uint32_t)b != (uint32_t)z || ((uint32_t)sizeof(b)) != 0U) + ((uint32_t)n | ((uint32_t)sizeof(d) != (uint32_t)y && ((uint32_t)p) != 0U ? (uint32_t)(sizeof(ga) / sizeof(ga[0])) : (uint32_t)a)));
            }
        }
    }
    L1: ;
    for (uint32_t b = 0; b < 2; b++) {
        {
            acc = acc * 31U + (((uint32_t)(((uint32_t)p & ((uint32_t)1U))) << ((uint32_t)(sizeof(ga) / sizeof(ga[0])) & 7U)) ^ (uint32_t)(((uint32_t)4095U) >= in4(((uint32_t)100U))));
            struct P p = { (uint8_t)((uint32_t)z), (uint16_t)(((uint32_t)sizeof(y) ^ (uint32_t)q)), (uint32_t)(((uint32_t)d & ((uint32_t)17U))) };
        }
        a -= (uint32_t)sizeof(q);
        uint8_t z = (uint8_t)(((((uint32_t)a >> (((uint32_t)257U) & 7U)) * (uint32_t)sizeof(p)) | (((uint32_t)sizeof(d) - (uint32_t)sizeof(y)) * ((uint32_t)j << ((uint32_t)(sizeof(ga) / sizeof(ga[0])) & 7U)))));
        ((z)++, z = (uint8_t)(((uint32_t)ga[((uint32_t)q) & 3] + (uint32_t)d)));
    }
    int16_t *n = &a;
    ((a)++, *n = (int16_t)(((((uint32_t)ga[((uint32_t)sizeof(d)) & 3] | ((uint32_t)100U)) - (in4(((uint32_t)1U)) != (uint32_t)*n ? (uint32_t)y : (uint32_t)z)) & (((uint32_t)ga[((uint32_t)ga[((uint32_t)*n) & 3]) & 3] & (uint32_t)sizeof(y)) * ((uint32_t)ga[((uint32_t)ga[((uint32_t)r) & 3]) & 3] & (uint32_t)(sizeof(ga) / sizeof(ga[0])))))));
    acc = acc * 31U + (uint32_t)sizeof(a);
    return acc ^ ((((uint32_t)*n - (uint32_t)j) >> (((uint32_t)y - (uint32_t)b) & 7U)) - (uint32_t)sizeof(d));
}

static uint32_t f1(TB j)
{
    uint32_t acc = 84U;
    j = (int16_t)(in4((uint32_t)ga[((uint32_t)sizeof(r)) & 3]) <= ((uint32_t)q * ((uint32_t)r | (uint32_t)ga[((uint32_t)a) & 3])) ? ((((uint32_t)j != (uint32_t)q || ((uint32_t)r) != 0U ? (uint32_t)sizeof(d) : (uint32_t)sizeof(y)) ^ ((uint32_t)5U)) - ((uint32_t)((uint32_t)a != (uint32_t)z) - ((uint32_t)sizeof(j) >> ((uint32_t)d & 7U)))) : (uint32_t)sizeof(q));
    int16_t *n = &j;
    if (((((uint32_t)257U) + (uint32_t)sizeof(a)) << (((uint32_t)sizeof(p) & ((uint32_t)31U)) & 7U)) != ((uint32_t)((uint32_t)ga[((uint32_t)j) & 3] > (uint32_t)(sizeof(ga) / sizeof(ga[0]))) | ((uint32_t)y ^ (uint32_t)ga[((uint32_t)sizeof(z)) & 3]))) return (uint32_t)((int32_t)((uint32_t)0U) < (int32_t)((uint32_t)j & (uint32_t)sizeof(p)));
    j -= (((uint32_t)7U) << (((uint32_t)y >= (uint32_t)*n ? ((uint32_t)sizeof(p) - (uint32_t)y) : (uint32_t)p) & 7U));
    j = (int16_t)(((uint32_t)j == (uint32_t)d ? (((uint32_t)3U) - (uint32_t)d) : (((uint32_t)100U) >= (uint32_t)sizeof(p) ? (uint32_t)*n : (uint32_t)*n)) <= (uint32_t)j ? ((uint32_t)*n ^ (((uint32_t)sizeof(a) << ((uint32_t)z & 7U)) & (uint32_t)((uint32_t)a >= (uint32_t)y))) : ((uint32_t)(f0(((uint32_t)7U), ((uint32_t)17U), (uint32_t)z) > (uint32_t)ga[((uint32_t)ga[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 3]) & 3]) - ((((uint32_t)31U) * ((uint32_t)1U)) ^ (uint32_t)ga[((uint32_t)sizeof(p)) & 3])));
    acc = acc * 31U + f0(((uint32_t)sizeof(p) & (uint32_t)j), (uint32_t)((uint32_t)sizeof(p) < ((uint32_t)2U)), ((uint32_t)*n + (uint32_t)d));
    acc = acc * 31U + ((uint32_t)(((uint32_t)d & ((uint32_t)1000U))) ^ (uint32_t)r);
    j ^= (((uint32_t)y - in1((uint32_t)z)) + (((uint32_t)a - (uint32_t)j) + (((uint32_t)1000U) * (uint32_t)q)));
    return acc ^ ((uint32_t)ga[((uint32_t)a) & 3] * ((((uint32_t)3U) <= (uint32_t)ga[((uint32_t)p) & 3] ? ((uint32_t)15U) : ((uint32_t)15U)) << ((((uint32_t)5U) > (uint32_t)q ? (uint32_t)p : (uint32_t)ga[((uint32_t)p) & 3]) & 7U)));
}

static uint32_t f2(void)
{
    uint32_t acc = 6U;
    if ((uint32_t)sizeof(q) < ((int32_t)((uint32_t)3U) < (int32_t)f1((uint32_t)d) ? (((uint32_t)1000U) | (uint32_t)n) : ((uint32_t)sizeof(r) + (uint32_t)n))) {
    } else {
    }
    static TA k = (uint8_t)1U;
    {
        uint32_t f1(int16_t);
        acc += f1((uint32_t)((int32_t)(uint32_t)q < (int32_t)(uint32_t)sizeof(p)));
        acc = acc * 31U + ((uint32_t)z * ((uint32_t)sizeof(r) != (uint32_t)y || (((uint32_t)31U)) != 0U ? (uint32_t)((int32_t)(uint32_t)q < (int32_t)(uint32_t)sizeof(y)) : ((uint32_t)y | in4(((uint32_t)31U)))));
    }
    acc = acc * 31U + ((((uint32_t)2U) & ((uint32_t)7U)) ? ((uint32_t)3U) : (((uint32_t)sizeof(r) | (uint32_t)a) & (uint32_t)(((uint32_t)255U) != (uint32_t)q)));
    {
        uint32_t n = (uint32_t)((((uint32_t)((((uint32_t)255U) & ((uint32_t)5U))) ^ (uint32_t)d) >> ((uint32_t)((uint32_t)sizeof(k) != ((uint32_t)9U) || ((uint32_t)z) != 0U) & 7U)));
    }
    k = (uint8_t)(in4(((uint32_t)255U)) != (uint32_t)ga[((uint32_t)a) & 3] ? (((uint32_t)ga[(((uint32_t)1000U)) & 3] << ((uint32_t)y & 7U)) == (((uint32_t)5U) << (((uint32_t)7U) & 7U)) ? ((uint32_t)7U) : ((uint32_t)(((uint32_t)y & ((uint32_t)7U))) << (((uint32_t)r < (uint32_t)r ? (uint32_t)z : (uint32_t)sizeof(r)) & 7U))) : (((uint32_t)ga[((uint32_t)y) & 3] == (uint32_t)k ? ((uint32_t)ga[(((uint32_t)100U)) & 3] & ((uint32_t)15U)) : (((uint32_t)31U) - (uint32_t)(sizeof(ga) / sizeof(ga[0])))) ^ (((uint32_t)sizeof(p) ^ (uint32_t)sizeof(y)) | ((int32_t)((uint32_t)100U) < (int32_t)(uint32_t)d ? (uint32_t)k : ((uint32_t)0U)))));
    acc = acc * 31U + (uint32_t)((((uint32_t)1U) * (uint32_t)q) >= ((uint32_t)z & (uint32_t)q));
    return acc ^ ((((uint32_t)sizeof(y) >> ((uint32_t)sizeof(a) & 7U)) | ((uint32_t)k + (uint32_t)d)) + (((uint32_t)sizeof(q) ^ (uint32_t)ga[((uint32_t)ga[((uint32_t)sizeof(p)) & 3]) & 3]) ^ (uint32_t)y));
}

static uint32_t f3(int8_t q, char p)
{
    uint32_t acc = 25U;
    p = (char)(((uint32_t)((uint32_t)sizeof(p) < ((uint32_t)31U)) * ((uint32_t)2U)) != (uint32_t)sizeof(a) ? (uint32_t)a : (uint32_t)ga[((((uint32_t)17U) * (uint32_t)ga[(((uint32_t)255U)) & 3])) & 3]);
    p = (char)(((uint32_t)((uint32_t)sizeof(a) != (uint32_t)ga[(((uint32_t)1000U)) & 3] && (((uint32_t)257U)) != 0U) + (uint32_t)z));
    for (unsigned char x = 0; x < 4; x++) {
        p = (char)(((((uint32_t)17U) | ((uint32_t)r == (uint32_t)q ? ((uint32_t)3U) : (uint32_t)d)) << ((uint32_t)x & 7U)));
        p = (char)(((uint32_t)sizeof(z) | (((uint32_t)x >> ((uint32_t)sizeof(q) & 7U)) + (((uint32_t)3U) - (uint32_t)ga[((uint32_t)a) & 3]))));
        (p)++;
        p = (char)((uint32_t)r);
    }
    p ^= (uint32_t)(((uint32_t)ga[((uint32_t)q) & 3] & (uint32_t)sizeof(z)) != ((int32_t)(uint32_t)(sizeof(ga) / sizeof(ga[0])) < (int32_t)(uint32_t)ga[((uint32_t)a) & 3] ? (uint32_t)sizeof(y) : (uint32_t)sizeof(a)));
    return acc ^ (uint32_t)y;
}

static uint32_t f4(uint32_t c)
{
    uint32_t acc = 15U;
    c = (uint32_t)(((uint32_t)((uint32_t)r >= (uint32_t)ga[((uint32_t)d) & 3]) | (((uint32_t)(sizeof(ga) / sizeof(ga[0])) - (uint32_t)ga[(in4(((uint32_t)2U))) & 3]) >> (((uint32_t)5U) & 7U))));
    c += (((uint32_t)ga[((uint32_t)ga[(((uint32_t)0U)) & 3]) & 3] <= ((uint32_t)100U) ? (uint32_t)ga[((uint32_t)a) & 3] : (uint32_t)sizeof(c)) ^ (uint32_t)((uint32_t)sizeof(n) >= (uint32_t)ga[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 3]));
    extern char q;
    for (TB c = 0; c < 3; c++) {
        acc = acc * 31U + (uint32_t)sizeof(r);
    }
    if (((uint32_t)ga[((uint32_t)d) & 3] >> (((uint32_t)(sizeof(ga) / sizeof(ga[0])) * in4(((uint32_t)17U))) & 7U)) <= ((((uint32_t)255U) + (uint32_t)sizeof(q)) - ((uint32_t)sizeof(c) * ((uint32_t)255U)))) return ((uint32_t)((uint32_t)p == (uint32_t)p) ^ ((((uint32_t)7U) << ((uint32_t)p & 7U)) ^ (((uint32_t)17U) >> ((uint32_t)a & 7U))));
    {
        uint32_t f1(int16_t);
        acc += f1(((int32_t)(uint32_t)y < (int32_t)(uint32_t)c ? (uint32_t)(sizeof(ga) / sizeof(ga[0])) : (uint32_t)sizeof(d)));
        c >>= 2;
        for (char c = 0; c < 4; c++) {
            {
            }
            extern uint32_t a;
            enum { q = 27, d = 8 };
        }
    }
    typedef unsigned char TB;
    return acc ^ ((uint32_t)(sizeof(ga) / sizeof(ga[0])) << ((in2(((uint32_t)31U), (uint32_t)sizeof(n)) * (uint32_t)((int32_t)(uint32_t)q < (int32_t)((uint32_t)7U))) & 7U));
}

static uint32_t f5(void)
{
    uint32_t acc = 41U;
    if ((uint32_t)z >= (((uint32_t)sizeof(d) + ((uint32_t)31U)) << (((uint32_t)q & ((uint32_t)7U)) & 7U))) {
        for (int16_t z = 0; z < 1; z++) {
            if (((uint32_t)ga[(((uint32_t)3U)) & 3] << (((uint32_t)ga[((uint32_t)sizeof(n)) & 3] * ((uint32_t)1000U)) & 7U)) == ((uint32_t)((uint32_t)a == (uint32_t)(sizeof(ga) / sizeof(ga[0]))) & (uint32_t)p)) {
                switch ((in4(((uint32_t)(sizeof(ga) / sizeof(ga[0])) != ((uint32_t)15U) && ((uint32_t)sizeof(a)) != 0U ? (uint32_t)ga[(((uint32_t)9U)) & 3] : (uint32_t)ga[((uint32_t)n) & 3]))) & 3U) {
                    TA n;
                    case 2: ;
                        n = (uint8_t)((uint32_t)ga[((uint32_t)sizeof(p)) & 3]);
                        {
                            ((n)++, n = (uint8_t)((uint32_t)y));
                        }
                        break;
                    case 0: ;
                        n = (uint8_t)(((uint32_t)p != ((uint32_t)0U) && ((uint32_t)r) != 0U ? (uint32_t)sizeof(a) : (uint32_t)r));
                        {
                            n = (uint8_t)((((uint32_t)ga[(((uint32_t)2U)) & 3] | ((uint32_t)p * (uint32_t)y)) * (uint32_t)r));
                        }
                        break;
                    case 3: ;
                        n = (uint8_t)(((uint32_t)sizeof(a) & (uint32_t)d));
                        uint8_t s8 = (uint8_t)((uint32_t)sizeof(y));
                        s8 = (uint8_t)((uint32_t)s8 + 1U);
                        acc += (uint32_t)s8;
                        {
                            n = (uint8_t)((((uint32_t)sizeof(p) & ((uint32_t)2U)) <= (uint32_t)z ? (uint32_t)q : (uint32_t)(sizeof(ga) / sizeof(ga[0]))));
                            TA b = (uint8_t)((((uint32_t)q != (uint32_t)q || (in4((uint32_t)sizeof(r))) != 0U ? (uint32_t)sizeof(r) : ((uint32_t)r | (uint32_t)d)) + (((uint32_t)a * ((uint32_t)3U)) << (((uint32_t)ga[(((uint32_t)1U)) & 3] ^ (uint32_t)n) & 7U))));
                            b = (uint8_t)(((uint32_t)y | (uint32_t)sizeof(n)));
                        }
                        break;
                    case 1: ;
                        n = (uint8_t)(((uint32_t)z == (uint32_t)d ? (uint32_t)r : (uint32_t)y));
                        {
                            TB z[8] = { (int16_t)((uint32_t)255U) };
                            acc = acc * 31U + (((uint32_t)n & (uint32_t)sizeof(y)) > (uint32_t)sizeof(a) ? (uint32_t)(((uint32_t)sizeof(d) & ((uint32_t)4095U))) : ((((uint32_t)0U) & (uint32_t)(sizeof(ga) / sizeof(ga[0]))) >> (((uint32_t)0U) & 7U)));
                        }
                        break;
                }
            } else {
                acc = acc * 31U + ((uint32_t)255U);
            }
            if ((uint32_t)n != (uint32_t)((uint32_t)ga[((uint32_t)z) & 3] < (uint32_t)q) || ((uint32_t)sizeof(n)) != 0U) {
                uint8_t n[4U + ((((uint32_t)ga[((uint32_t)a) & 3] & (uint32_t)d)) & 3U)];
                for (uint32_t vi = 0U; vi < 4U; vi++) n[vi] = (uint8_t)(((uint32_t)257U));
                acc = acc * 31U + ((((uint32_t)sizeof(r) << (f1((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 7U)) & ((int32_t)((uint32_t)7U) < (int32_t)(uint32_t)sizeof(d) ? (uint32_t)ga[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 3] : (uint32_t)sizeof(y))) | (uint32_t)(sizeof(ga) / sizeof(ga[0])));
            }
            unsigned char t[4U + ((((uint32_t)r & (uint32_t)sizeof(n))) & 3U)];
            for (uint32_t vi = 0U; vi < 4U; vi++) t[vi] = (unsigned char)((uint32_t)sizeof(y));
            t[(((uint32_t)sizeof(y) >> ((uint32_t)z & 7U))) & 3] |= (uint32_t)((uint32_t)n == ((uint32_t)sizeof(q) == (uint32_t)n ? f1((uint32_t)sizeof(q)) : (uint32_t)sizeof(z)));
        }
    }
    acc = acc * 31U + ((uint32_t)d << (((uint32_t)sizeof(n) != (uint32_t)(sizeof(ga) / sizeof(ga[0])) ? ((uint32_t)9U) : ((uint32_t)z & (uint32_t)sizeof(n))) & 7U));
    {
        uint32_t f4(uint32_t);
        acc += f4(((uint32_t)p >= (uint32_t)q ? ((uint32_t)255U) : (uint32_t)a));
        for (char z = 0; z < 4; z++) {
            switch ((((uint32_t)((uint32_t)y > (uint32_t)n) <= ((uint32_t)y << ((uint32_t)ga[(((uint32_t)255U)) & 3] & 7U)) ? ((f0((uint32_t)r, (uint32_t)sizeof(d), (uint32_t)sizeof(q)) > ((uint32_t)17U) ? (uint32_t)z : ((uint32_t)5U)) ^ (uint32_t)a) : ((uint32_t)sizeof(p) >> (((uint32_t)y >= (uint32_t)sizeof(y) ? (uint32_t)p : (uint32_t)a) & 7U)))) & 3U) {
                uint8_t b;
                case 0: ;
                    b = (uint8_t)(((uint32_t)sizeof(n) > (uint32_t)a ? (uint32_t)sizeof(y) : (uint32_t)r));
                    char s9 = (char)((uint32_t)z);
                    s9 = (char)((uint32_t)s9 + 1U);
                    acc += (uint32_t)s9;
                    {
                        b_u8(&b, (((uint32_t)255U) << ((uint32_t)sizeof(z) & 7U)));
                        for (TB y = 0; y < 2; y++) {
                            b = (uint8_t)(((uint32_t)sizeof(n) << ((uint32_t)sizeof(r) & 7U)));
                            ((b)--, b = (uint8_t)((((uint32_t)n + (uint32_t)r) << ((uint32_t)sizeof(a) & 7U))));
                            b = (uint8_t)((((((uint32_t)257U) << ((uint32_t)p & 7U)) ^ ((uint32_t)15U)) | ((f1(((uint32_t)15U)) << ((uint32_t)d & 7U)) ^ ((uint32_t)a >> (((uint32_t)1U) & 7U)))));
                            b = (uint8_t)(((((uint32_t)sizeof(d) - (uint32_t)z) - (uint32_t)sizeof(y)) >> ((((uint32_t)sizeof(z) - (uint32_t)y) - (f2() * (uint32_t)sizeof(p))) & 7U)));
                        }
                        extern int16_t d;
                    }
                case 2: ;
                    b = (uint8_t)((uint32_t)sizeof(r));
                    uint32_t s10 = (uint32_t)((uint32_t)sizeof(p));
                    s10 = (uint32_t)((uint32_t)s10 + 1U);
                    acc += (uint32_t)s10;
                    {
                        acc = acc * 31U + ((uint32_t)((uint32_t)sizeof(a) != ((uint32_t)3U)) - ((int32_t)(uint32_t)sizeof(d) < (int32_t)(uint32_t)p ? ((uint32_t)sizeof(b) != ((uint32_t)255U) || ((uint32_t)q) != 0U ? (uint32_t)a : (uint32_t)b) : ((uint32_t)0U)));
                        b = (uint8_t)(((uint32_t)ga[((uint32_t)sizeof(d)) & 3] >> ((((uint32_t)y - ((uint32_t)100U)) - (((uint32_t)17U) & (uint32_t)ga[((uint32_t)sizeof(p)) & 3])) & 7U)));
                    }
                default: ;
                    b = (uint8_t)((uint32_t)n);
                    (b)++;
            }
        }
        register int8_t i = (int8_t)((uint32_t)(((uint32_t)n + f2()) == (((uint32_t)257U) | (uint32_t)d)));
    }
    const int16_t a = (int16_t)((((uint32_t)q == (uint32_t)(sizeof(ga) / sizeof(ga[0])) ? ((uint32_t)sizeof(n) ^ (uint32_t)(sizeof(ga) / sizeof(ga[0]))) : (uint32_t)r) * (uint32_t)y));
    return acc ^ ((uint32_t)((uint32_t)sizeof(q) != (uint32_t)r || ((uint32_t)d) != 0U) * ((uint32_t)((uint32_t)y <= (uint32_t)sizeof(y)) * ((uint32_t)5U)));
}

static uint32_t f6(char a, uint8_t j)
{
    uint32_t acc = 48U;
    {
        a = (char)((uint32_t)(((uint32_t)a & (uint32_t)ga[((uint32_t)j) & 3]) >= ((uint32_t)ga[(in4(((uint32_t)257U))) & 3] & (uint32_t)r)));
        ((j)++, j = (uint8_t)((((uint32_t)ga[((uint32_t)sizeof(j)) & 3] > ((uint32_t)3U) ? ((uint32_t)ga[((uint32_t)n) & 3] | (uint32_t)a) : (uint32_t)(sizeof(ga) / sizeof(ga[0]))) | (uint32_t)p)));
        {
            int16_t b = (int16_t)((uint32_t)sizeof(n));
            ++(j);
            b += (((uint32_t)3U) * (uint32_t)((uint32_t)ga[((uint32_t)d) & 3] == (uint32_t)b));
            a = (char)(((uint32_t)sizeof(j) + ((uint32_t)sizeof(q) + ((uint32_t)r ^ (uint32_t)a))));
        }
    }
    acc = acc * 31U + (uint32_t)(((uint32_t)a << (f2() & 7U)) != ((uint32_t)a * (uint32_t)a) && (((uint32_t)a * (uint32_t)sizeof(d))) != 0U);
    {
        uint32_t in2(uint32_t, uint32_t);
        acc += in2((uint32_t)ga[(((uint32_t)7U)) & 3], (((uint32_t)4095U) + (uint32_t)r));
        for (TA c = 0; c < 2; c++) {
            {
                uint8_t w11 = 0;
                do {
                    w11++;
                    if ((uint32_t)(sizeof(ga) / sizeof(ga[0])) < (uint32_t)sizeof(p)) return ((uint32_t)(((uint32_t)q & ((uint32_t)0U))) << ((uint32_t)((int32_t)(uint32_t)ga[((uint32_t)p) & 3] < (int32_t)(uint32_t)sizeof(z)) & 7U));
                    if (((uint32_t)sizeof(y) << ((in4(((uint32_t)7U)) == (uint32_t)d ? (uint32_t)sizeof(c) : ((uint32_t)0U)) & 7U)) > ((uint32_t)y - ((uint32_t)sizeof(j) - (uint32_t)sizeof(n)))) {
                        a ^= (((uint32_t)((uint32_t)p >= (uint32_t)j) + (((uint32_t)d & ((uint32_t)4095U)) ? (uint32_t)sizeof(q) : ((uint32_t)3U))) & (((uint32_t)j - (uint32_t)sizeof(c)) ^ (((uint32_t)0U) + (uint32_t)q)));
                        j >>= 3;
                        acc = acc * 31U + (((uint32_t)j & (uint32_t)sizeof(q)) != ((uint32_t)d ^ ((uint32_t)2U)) && (((uint32_t)c & (uint32_t)p)) != 0U ? f4((uint32_t)q) : (((uint32_t)c >> ((uint32_t)sizeof(r) & 7U)) << (((uint32_t)ga[(((uint32_t)5U)) & 3] ^ ((uint32_t)15U)) & 7U)));
                    }
                    uint16_t *q = ga;
                } while (w11 < 3);
            }
        }
    }
    typedef uint8_t TA;
    for (uint16_t j = 0; j < 2; j++) {
        TB q = (int16_t)(sizeof(q) + (uint32_t)((uint32_t)y <= ((uint32_t)1U)));
        if ((uint32_t)p != ((uint32_t)1000U)) goto I12;
        {
            uint16_t r = (uint16_t)((uint32_t)sizeof(q));
            acc += (uint32_t)r;
            I12: r = (uint16_t)(((uint32_t)257U));
            acc = acc * 31U + (((uint32_t)(((uint32_t)17U) != (uint32_t)sizeof(q) && ((uint32_t)sizeof(r)) != 0U) & ((uint32_t)1U)) ? (((uint32_t)p - (uint32_t)sizeof(d)) | (f0((uint32_t)j, (uint32_t)sizeof(n), (uint32_t)n) & (uint32_t)sizeof(n))) : (uint32_t)ga[(((uint32_t)257U)) & 3]);
            typedef uint16_t TB;
            a = (char)((f0(((uint32_t)31U), (uint32_t)r, (uint32_t)ga[(((uint32_t)2U)) & 3]) & (((uint32_t)sizeof(q) ^ (uint32_t)sizeof(y)) * ((uint32_t)y - ((uint32_t)255U)))));
        }
    }
    return acc ^ ((((uint32_t)q | (uint32_t)q) ^ (uint32_t)sizeof(d)) << ((uint32_t)ga[((uint32_t)d) & 3] & 7U));
}

int main(void)
{
    uint32_t k;
    for (k = 0U; k < 3U; k++) {
        pr(f0(k * 7U + 113U, k * 9U + 178U, k * 8U + 152U));
        pr(f1(k * 7U + 78U));
        pr(f2());
        pr(f3(k * 8U + 161U, k * 1U + 163U));
        pr(f4(k * 8U + 175U));
        pr(f5());
        pr(f6(k * 8U + 162U, k * 6U + 180U));
        pr(rc1(k + 2U) + rc2(k + 1U, 3));
        pr(in1(k) + in2(k, 5U) + in3((uint8_t)k) + in4(k));
    }
    pr((uint32_t)z);
    pr((uint32_t)p);
    pr((uint32_t)n);
    pr((uint32_t)q);
    pr((uint32_t)y);
    pr((uint32_t)a);
    pr((uint32_t)d);
    pr((uint32_t)r);
    pr(ga[0] + ga[1] + ga[2] + ga[3]);
    pr(gp.a + gp.b + gp.c);
    return 0;
}
