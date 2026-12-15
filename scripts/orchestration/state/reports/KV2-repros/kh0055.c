#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>

typedef uint8_t TA;
typedef int16_t TB;
struct P { uint8_t a; uint16_t b; uint32_t c; };
uint32_t gh;
uint8_t y = (uint8_t)200u;
int16_t k = (int16_t)77u;
int8_t x = (int8_t)77u;
unsigned char a = (unsigned char)77u;
char p = (char)1u;
uint32_t q = (uint32_t)200u;
uint16_t i = (uint16_t)5u;
int8_t d = (int8_t)5u;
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


static uint32_t kr1(a, b, c)
    uint8_t a;
    int16_t b;
    uint32_t c;
{
    uint32_t r = c;
    {
        uint8_t b = (uint8_t)(a + 3);
        r += b;
        {
            int16_t a = (int16_t)(b - 9);
            r ^= (uint32_t)a;
            a++;
            r += (uint32_t)a;
        }
        r += a;
    }
    r += (uint32_t)b;
    return r;
}


static uint32_t va1(uint32_t n, ...)
{
    va_list ap;
    uint32_t s = 0U;
    uint32_t i;
    va_start(ap, n);
    for (i = 0U; i < n; i++) {
        uint32_t v = va_arg(ap, uint32_t);
        {
            uint8_t i = (uint8_t)v;
            s += i;
        }
        s = s * 3U + v;
    }
    va_end(ap);
    return s;
}

static uint32_t f0(void)
{
    uint32_t acc = 84U;
    for (int8_t j = 0; j < 1; j++) {
        for (uint16_t k = 0; k < 4; k++) {
            if ((((uint32_t)sizeof(j) >> ((uint32_t)sizeof(j) & 7U)) - (uint32_t)sizeof(y)) > (uint32_t)ga[((uint32_t)j) & 3]) {
            } else {
                uint16_t *k = ga;
            }
        }
        for (int16_t k = 0; k < 4; k++) {
            {
                uint8_t w1 = 0;
                while (w1 < 4) {
                    w1++;
                    if ((uint32_t)((((uint32_t)7U) & ((uint32_t)0U))) != (uint32_t)(((uint32_t)15U) < (uint32_t)i) || ((((uint32_t)q + (uint32_t)j) - ((uint32_t)sizeof(j) ^ (uint32_t)sizeof(j)))) != 0U) continue;
                    register TB a = (int16_t)(sizeof(a) + ((uint32_t)i != (uint32_t)y && ((uint32_t)y) != 0U ? ((uint32_t)ga[((uint32_t)x) & 3] << ((uint32_t)sizeof(j) & 7U)) : ((uint32_t)2U)));
                }
            }
        }
    }
    unsigned char p = (unsigned char)(((((uint32_t)sizeof(i) + ((uint32_t)9U)) << (((uint32_t)i + (uint32_t)ga[((uint32_t)x) & 3]) & 7U)) - (uint32_t)((uint32_t)(sizeof(ga) / sizeof(ga[0])) >= (uint32_t)sizeof(q))));
    for (TB r = 0; r < 3; r++) {
        b_u8(&p, ((uint32_t)4095U));
        p = (unsigned char)((((((uint32_t)3U) * ((uint32_t)100U)) & (((uint32_t)7U) << ((uint32_t)p & 7U))) - (uint32_t)((uint32_t)ga[((uint32_t)sizeof(x)) & 3] != (uint32_t)q || (((uint32_t)1000U)) != 0U)));
    }
    acc = acc * 31U + ((((uint32_t)q | (uint32_t)p) | (((uint32_t)255U) + (uint32_t)k)) & ((((uint32_t)9U) < (uint32_t)ga[((uint32_t)sizeof(a)) & 3] ? kr1((uint8_t)((uint32_t)ga[((uint32_t)k) & 3]), (int16_t)((uint32_t)sizeof(y)), (uint32_t)((uint32_t)sizeof(d))) : (uint32_t)ga[((uint32_t)a) & 3]) | (uint32_t)sizeof(d)));
    p += (uint32_t)sizeof(d);
    p = (unsigned char)((((kr1((uint8_t)((uint32_t)ga[(((uint32_t)255U)) & 3]), (int16_t)((uint32_t)ga[((uint32_t)ga[(((uint32_t)7U)) & 3]) & 3]), (uint32_t)((uint32_t)sizeof(q))) >> ((uint32_t)x & 7U)) - ((uint32_t)7U)) & ((uint32_t)9U)) ? ((uint32_t)k * (((uint32_t)2U) | ((uint32_t)x << ((uint32_t)d & 7U)))) : (uint32_t)((uint32_t)ga[((uint32_t)d) & 3] <= ((uint32_t)y | (uint32_t)x)));
    return acc ^ (uint32_t)((uint32_t)ga[((uint32_t)p) & 3] > ((uint32_t)4095U));
}

static uint32_t f1(char t)
{
    uint32_t acc = 40U;
    ((t)++, t = (char)(kr1((uint8_t)((((uint32_t)1U) << ((uint32_t)sizeof(p) & 7U))), (int16_t)((uint32_t)((int32_t)(uint32_t)a < (int32_t)((uint32_t)1000U))), (uint32_t)(((uint32_t)ga[((uint32_t)d) & 3] - (uint32_t)y)))));
    int32_t y = (int32_t)((uint32_t)d);
    t -= (((((uint32_t)2U) << (kr1((uint8_t)((uint32_t)ga[((uint32_t)p) & 3]), (int16_t)((uint32_t)p), (uint32_t)((uint32_t)sizeof(a))) & 7U)) * (((uint32_t)1U) * (uint32_t)q)) << (((uint32_t)sizeof(a) - (uint32_t)ga[((uint32_t)i) & 3]) & 7U));
    if ((((uint32_t)15U) <= (uint32_t)sizeof(q) ? ((uint32_t)ga[((uint32_t)a) & 3] ^ (uint32_t)(sizeof(ga) / sizeof(ga[0]))) : (uint32_t)(sizeof(ga) / sizeof(ga[0]))) > ((f0() << ((uint32_t)sizeof(y) & 7U)) * (uint32_t)sizeof(y))) {
        for (unsigned char t = 0; t < 4; t++) {
            uint16_t y[4U + ((((uint32_t)sizeof(i) & (uint32_t)ga[((uint32_t)k) & 3])) & 3U)];
            for (uint32_t vi = 0U; vi < 4U; vi++) y[vi] = (uint16_t)(((uint32_t)x ^ (uint32_t)sizeof(d)));
            y[((uint32_t)sizeof(i)) & 3] >>= 1;
            y[((uint32_t)((int32_t)(uint32_t)a < (int32_t)(uint32_t)t)) & 3] -= (((uint32_t)sizeof(k) < (uint32_t)i ? (uint32_t)k : ((uint32_t)2U)) <= (((uint32_t)0U) | (uint32_t)i) ? ((uint32_t)ga[((uint32_t)sizeof(d)) & 3] << (((uint32_t)i * (uint32_t)sizeof(t)) & 7U)) : ((uint32_t)7U));
        }
        acc = acc * 31U + (uint32_t)sizeof(k);
        acc = acc * 31U + ((((uint32_t)sizeof(p) << (((uint32_t)7U) & 7U)) * kr1((uint8_t)((uint32_t)sizeof(k)), (int16_t)((uint32_t)x), (uint32_t)((uint32_t)(sizeof(ga) / sizeof(ga[0]))))) - ((uint32_t)t + (((uint32_t)3U) ^ (uint32_t)sizeof(t))));
        switch (((((uint32_t)5U) + ((uint32_t)ga[((uint32_t)q) & 3] ^ (uint32_t)sizeof(a)))) & 3U) {
            uint32_t a;
            case 2: ;
                a = (uint32_t)(((uint32_t)sizeof(y) - (uint32_t)sizeof(t)));
                {
                    t = (char)((uint32_t)((uint32_t)a >= ((uint32_t)q != (uint32_t)sizeof(t) && ((uint32_t)p) != 0U ? (uint32_t)t : (uint32_t)p)));
                }
                break;
            case 3: ;
                a = (uint32_t)((uint32_t)p);
                char s2 = (char)((((uint32_t)2U) ^ (uint32_t)p));
                s2 = (char)((uint32_t)s2 + 1U);
                acc += (uint32_t)s2;
                {
                    {
                        {
                            y *= ((((uint32_t)a - ((uint32_t)17U)) >> ((((uint32_t)255U) * (uint32_t)d) & 7U)) << ((((uint32_t)k * (uint32_t)t) >> ((uint32_t)a & 7U)) & 7U));
                            t = (char)((uint32_t)sizeof(k) != (uint32_t)q || ((uint32_t)((uint32_t)i > ((uint32_t)7U))) != 0U ? (uint32_t)d : ((uint32_t)15U));
                        }
                        y ^= (((uint32_t)y != (uint32_t)sizeof(x) && ((uint32_t)a) != 0U ? ((uint32_t)t + (uint32_t)q) : ((uint32_t)sizeof(t) ^ ((uint32_t)0U))) + (uint32_t)((uint32_t)sizeof(i) != ((uint32_t)17U) && ((uint32_t)k) != 0U));
                        char *d = &t;
                        a *= (uint32_t)((int32_t)(uint32_t)*d < (int32_t)((uint32_t)t & ((uint32_t)3U)));
                        acc = acc * 31U + (((uint32_t)((uint32_t)k != (uint32_t)ga[((uint32_t)*d) & 3] && ((uint32_t)q) != 0U) + (uint32_t)sizeof(p)) + ((f0() - (uint32_t)ga[((uint32_t)a) & 3]) + ((uint32_t)ga[((uint32_t)sizeof(y)) & 3] ^ ((uint32_t)7U))));
                    }
                }
                break;
            case 0: ;
                a = (uint32_t)((((uint32_t)255U) <= (uint32_t)q ? (uint32_t)ga[((uint32_t)ga[((uint32_t)sizeof(p)) & 3]) & 3] : f0()));
                {
                    y -= ((uint32_t)(((uint32_t)sizeof(k) & ((uint32_t)3U))) ^ (((uint32_t)x & ((uint32_t)257U)) & ((uint32_t)sizeof(t) << ((uint32_t)ga[((uint32_t)y) & 3] & 7U))));
                }
        }
    } else {
        for (TA t = 0; t < 3; t++) {
            register TA t = (uint8_t)((((uint32_t)a | ((uint32_t)d + (uint32_t)ga[(kr1((uint8_t)((uint32_t)sizeof(x)), (int16_t)((uint32_t)i), (uint32_t)((uint32_t)(sizeof(ga) / sizeof(ga[0]))))) & 3])) | ((uint32_t)3U)));
        }
    }
    acc = acc * 31U + (uint32_t)((uint32_t)((uint32_t)t != (uint32_t)sizeof(t) || ((uint32_t)sizeof(x)) != 0U) != (uint32_t)sizeof(q) || ((uint32_t)k) != 0U);
    int16_t z = (int16_t)(((((uint32_t)a & ((uint32_t)7U)) * ((uint32_t)sizeof(a) - (uint32_t)sizeof(x))) << ((uint32_t)y & 7U)));
    return acc ^ ((uint32_t)((uint32_t)sizeof(i) == (uint32_t)i) | (((uint32_t)sizeof(a) >> ((uint32_t)t & 7U)) >> ((uint32_t)t & 7U)));
}

static uint32_t f2(int32_t q)
{
    uint32_t acc = 11U;
    q -= ((uint32_t)d | ((uint32_t)x >> (((uint32_t)k == (uint32_t)sizeof(y) ? (uint32_t)sizeof(p) : ((uint32_t)100U)) & 7U)));
    q = (int32_t)((((uint32_t)(sizeof(ga) / sizeof(ga[0])) << (((uint32_t)17U) & 7U)) | ((uint32_t)ga[((uint32_t)sizeof(q)) & 3] >> ((uint32_t)sizeof(d) & 7U))) > (((uint32_t)p - ((uint32_t)17U)) & ((uint32_t)5U)) ? (uint32_t)x : (uint32_t)sizeof(x));
    int32_t *x = &q;
    const TB k = (int16_t)((((uint32_t)(((uint32_t)7U) != ((uint32_t)17U) || (f1((uint32_t)sizeof(y))) != 0U) - (uint32_t)ga[((uint32_t)ga[((uint32_t)d) & 3]) & 3]) << (((((uint32_t)31U) & ((uint32_t)15U)) ? ((uint32_t)y | (uint32_t)ga[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 3]) : ((uint32_t)d - (uint32_t)a)) & 7U)));
    return acc ^ ((((uint32_t)d >> ((uint32_t)*x & 7U)) << ((uint32_t)*x & 7U)) ^ ((uint32_t)((uint32_t)*x > kr1((uint8_t)((uint32_t)i), (int16_t)((uint32_t)ga[((uint32_t)q) & 3]), (uint32_t)((uint32_t)p))) >> (((uint32_t)sizeof(p) + ((uint32_t)7U)) & 7U)));
}

static uint32_t f3(uint8_t q, TA n, TA y)
{
    uint32_t acc = 1U;
    for (TB b = 0; b < 3; b++) {
        acc = acc * 31U + (uint32_t)q;
        n = (uint8_t)(((int32_t)((uint32_t)x << ((uint32_t)sizeof(k) & 7U)) < (int32_t)f0() ? (((uint32_t)a & (uint32_t)a) << ((uint32_t)sizeof(n) & 7U)) : (uint32_t)x));
        TA i[2] = { (uint8_t)((uint32_t)0U), (uint8_t)((uint32_t)15U) };
        ((q)++, y = (uint8_t)(((uint32_t)9U)));
    }
    q = (uint8_t)((uint32_t)sizeof(q));
    for (int8_t n = 0; n < 3; n++) {
        {
            extern uint32_t q;
            TB r[4] = { (int16_t)((uint32_t)1U) };
            if (((int32_t)(uint32_t)sizeof(q) < (int32_t)(uint32_t)sizeof(p) ? (uint32_t)r[((uint32_t)ga[(((uint32_t)255U)) & 3]) & 3] : (uint32_t)((uint32_t)i != (uint32_t)sizeof(n) && ((uint32_t)(sizeof(ga) / sizeof(ga[0]))) != 0U)) < (((uint32_t)sizeof(a) - (uint32_t)sizeof(d)) & ((uint32_t)d & (uint32_t)sizeof(p)))) {
                int32_t p = (int32_t)(sizeof(p) + (uint32_t)(sizeof(ga) / sizeof(ga[0])));
                y = (uint8_t)(((((uint32_t)q & (uint32_t)sizeof(p)) - ((uint32_t)sizeof(y) | (uint32_t)a)) | ((uint32_t)sizeof(n) << (((uint32_t)sizeof(i) < (uint32_t)sizeof(i) ? (uint32_t)p : ((uint32_t)5U)) & 7U))));
            }
            (y)--;
        }
        ((q)++, q = (uint8_t)(((((uint32_t)ga[((uint32_t)q) & 3] + (uint32_t)sizeof(d)) & ((uint32_t)100U)) ? (((uint32_t)ga[((uint32_t)x) & 3] & ((uint32_t)257U)) ? ((uint32_t)x | (uint32_t)p) : (uint32_t)(((uint32_t)5U) >= f1((uint32_t)d))) : (uint32_t)a)));
        {
            acc = acc * 31U + (uint32_t)sizeof(a);
            uint16_t d[4] = { (uint16_t)((uint32_t)5U) };
            q = (uint8_t)((((uint32_t)y + (uint32_t)i) & (uint32_t)d[(((uint32_t)7U)) & 3]) < (((uint32_t)sizeof(p) & (uint32_t)sizeof(y)) >> (((uint32_t)i ^ (uint32_t)y) & 7U)) ? (uint32_t)a : (uint32_t)sizeof(y));
            uint16_t x = (uint16_t)((((uint32_t)ga[((uint32_t)y) & 3] - ((uint32_t)sizeof(q) ^ (uint32_t)k)) - (uint32_t)n));
        }
    }
    register int8_t z = (int8_t)(((((uint32_t)5U) ^ ((uint32_t)sizeof(y) + (uint32_t)n)) ^ ((uint32_t)(sizeof(ga) / sizeof(ga[0])) != (uint32_t)q && (((uint32_t)5U)) != 0U ? ((uint32_t)sizeof(y) | (uint32_t)i) : (uint32_t)(((uint32_t)7U) == (uint32_t)ga[((uint32_t)k) & 3]))));
    q = (uint8_t)(((((uint32_t)y | (uint32_t)i) - ((uint32_t)x | (uint32_t)ga[((uint32_t)p) & 3])) >> ((uint32_t)q & 7U)));
    n = (uint8_t)((uint32_t)(((uint32_t)ga[(((uint32_t)2U)) & 3] | (uint32_t)z) > (((uint32_t)7U) ^ (uint32_t)n)));
    (y)--;
    int16_t i = (int16_t)((uint32_t)z);
    return acc ^ (((uint32_t)ga[((uint32_t)sizeof(p)) & 3] != (uint32_t)q || ((uint32_t)x) != 0U ? (uint32_t)k : ((uint32_t)100U)) & ((uint32_t)((uint32_t)y == (uint32_t)sizeof(y)) & (uint32_t)n));
}

static uint32_t f4(int8_t p, TB k)
{
    uint32_t acc = 64U;
    acc = acc * 31U + (uint32_t)sizeof(p);
    p ^= (uint32_t)q;
    acc = acc * 31U + ((uint32_t)5U);
    if (((uint32_t)i << ((uint32_t)ga[((uint32_t)x) & 3] & 7U)) != f0() || (((uint32_t)sizeof(d) >> ((uint32_t)x & 7U))) != 0U) return (((uint32_t)i | (uint32_t)i) >= ((uint32_t)ga[((uint32_t)i) & 3] * (uint32_t)ga[((uint32_t)ga[((uint32_t)y) & 3]) & 3]) ? (((uint32_t)ga[((uint32_t)sizeof(d)) & 3] == ((uint32_t)4095U) ? (uint32_t)sizeof(x) : (uint32_t)a) << (((uint32_t)1000U) & 7U)) : ((uint32_t)((uint32_t)sizeof(q) >= (uint32_t)ga[((uint32_t)x) & 3]) >> ((uint32_t)((uint32_t)sizeof(a) != ((uint32_t)5U)) & 7U)));
    int16_t q[8] = { (int16_t)((uint32_t)1U), (int16_t)((uint32_t)1000U), (int16_t)((uint32_t)2U), (int16_t)((uint32_t)5U), (int16_t)((uint32_t)9U), (int16_t)((uint32_t)9U), (int16_t)((uint32_t)31U), (int16_t)((uint32_t)257U) };
    k = (int16_t)((uint32_t)d);
    if ((int32_t)(uint32_t)q[((uint32_t)sizeof(x)) & 7] < (int32_t)(uint32_t)(f1(((uint32_t)255U)) == (uint32_t)p)) {
        p = (int8_t)(((uint32_t)((uint32_t)y != (uint32_t)p || ((uint32_t)i) != 0U) << (((uint32_t)5U) & 7U)));
        uint8_t k = (uint8_t)((((f3((uint32_t)a, (uint32_t)p, ((uint32_t)255U)) << ((uint32_t)(sizeof(q) / sizeof(q[0])) & 7U)) >> (((uint32_t)a + (uint32_t)(sizeof(q) / sizeof(q[0]))) & 7U)) - (uint32_t)((int32_t)(uint32_t)sizeof(p) < (int32_t)(uint32_t)d)));
    } else {
        p &= (((int32_t)(uint32_t)i < (int32_t)((uint32_t)5U) ? (uint32_t)d : (uint32_t)y) >= ((uint32_t)y * ((uint32_t)257U)) ? (((uint32_t)p >> ((uint32_t)d & 7U)) ^ (uint32_t)((uint32_t)sizeof(k) != (uint32_t)p || ((uint32_t)a) != 0U)) : (uint32_t)sizeof(d));
        acc = acc * 31U + ((uint32_t)1U);
        ((p)++, k = (int16_t)(((uint32_t)1U)));
    }
    return acc ^ ((uint32_t)0U);
}

static uint32_t f5(TA i)
{
    uint32_t acc = 57U;
    struct P z = { (uint8_t)((((uint32_t)y & ((uint32_t)100U)) ? ((uint32_t)17U) : (uint32_t)ga[((uint32_t)sizeof(i)) & 3])), (uint16_t)(((uint32_t)sizeof(a) ^ (uint32_t)sizeof(a))), ((uint32_t)q ^ (uint32_t)ga[((uint32_t)sizeof(a)) & 3]) };
    if ((uint32_t)x != ((uint32_t)k - ((uint32_t)p & f4((uint32_t)k, (uint32_t)sizeof(k)))) && (((uint32_t)ga[((uint32_t)k) & 3] + ((uint32_t)q >> ((uint32_t)z.c & 7U)))) != 0U) {
        i = (uint8_t)((uint32_t)i);
        i = (uint8_t)((uint32_t)z.a != ((uint32_t)z.c + ((uint32_t)a & (uint32_t)y)) ? ((((uint32_t)15U) | ((uint32_t)2U)) ^ ((uint32_t)((int32_t)((uint32_t)31U) < (int32_t)(uint32_t)ga[((uint32_t)ga[((uint32_t)a) & 3]) & 3]) | ((uint32_t)x | ((uint32_t)255U)))) : (uint32_t)sizeof(d));
        {
            i *= (uint32_t)(((uint32_t)i >> ((uint32_t)d & 7U)) != (f3((uint32_t)ga[(((uint32_t)7U)) & 3], (uint32_t)x, (uint32_t)z.a) & ((uint32_t)0U)));
            i ^= (uint32_t)((uint32_t)(((uint32_t)x & ((uint32_t)15U))) == (uint32_t)d);
            switch (((uint32_t)(((uint32_t)z.a > ((uint32_t)4095U) ? (uint32_t)z.b : (uint32_t)sizeof(a)) != (f0() - (uint32_t)i) && ((uint32_t)z.c) != 0U)) & 3U) {
                case 0: ;
                    int8_t s3 = (int8_t)((uint32_t)(((uint32_t)ga[((uint32_t)ga[(((uint32_t)1000U)) & 3]) & 3] & ((uint32_t)0U))));
                    s3 = (int8_t)((uint32_t)s3 + 1U);
                    acc += (uint32_t)s3;
                    {
                        b_u8(&i, (uint32_t)sizeof(i));
                        i -= (uint32_t)q;
                        if ((uint32_t)q != (((uint32_t)k - (uint32_t)sizeof(y)) & (((uint32_t)2U) & (uint32_t)q)) || ((uint32_t)x) != 0U) {
                            acc = acc * 31U + (uint32_t)((int32_t)(uint32_t)d < (int32_t)((uint32_t)y >> ((uint32_t)z.c & 7U)));
                            i = (uint8_t)((((uint32_t)p - f2((uint32_t)ga[((uint32_t)sizeof(k)) & 3])) | ((uint32_t)sizeof(k) - (uint32_t)y)) != ((((uint32_t)0U) << ((uint32_t)q & 7U)) >> ((((uint32_t)4095U) ^ (uint32_t)sizeof(i)) & 7U)) || ((uint32_t)a) != 0U ? (uint32_t)d : ((((uint32_t)x ^ (uint32_t)a) * (uint32_t)a) >> (((uint32_t)z.c | ((uint32_t)x > (uint32_t)sizeof(k) ? (uint32_t)sizeof(a) : (uint32_t)p)) & 7U)));
                        }
                    }
                case 1: ;
                    {
                        acc = acc * 31U + ((uint32_t)1000U);
                        i = (uint8_t)((int32_t)(uint32_t)d < (int32_t)((uint32_t)i * (uint32_t)((int32_t)(uint32_t)p < (int32_t)((uint32_t)31U))) ? (uint32_t)d : (((uint32_t)255U) * (uint32_t)ga[((uint32_t)sizeof(a)) & 3]));
                        {
                            i = (uint8_t)((((uint32_t)i + (uint32_t)z.b) ^ ((uint32_t)q << ((uint32_t)y & 7U))) > (f1((uint32_t)sizeof(a)) | ((uint32_t)1U)) ? ((((uint32_t)q != ((uint32_t)2U) || (((uint32_t)3U)) != 0U ? ((uint32_t)31U) : ((uint32_t)9U)) >> (((uint32_t)17U) & 7U)) ^ ((uint32_t)k + (uint32_t)(((uint32_t)q & ((uint32_t)4095U))))) : ((uint32_t)z.a + (uint32_t)(((uint32_t)z.a & ((uint32_t)15U)))));
                            i <<= 1;
                        }
                    }
                    break;
                case 3: ;
                    {
                        (i)++;
                    }
                    break;
                case 2: ;
                    TB s4 = (int16_t)(((uint32_t)z.a ^ (uint32_t)a));
                    s4 = (int16_t)((uint32_t)s4 + 1U);
                    acc += (uint32_t)s4;
                    {
                        {
                            i = (uint8_t)((((uint32_t)9U) - (((int32_t)((uint32_t)15U) < (int32_t)((uint32_t)31U) ? (uint32_t)ga[((uint32_t)q) & 3] : (uint32_t)z.a) >> (((uint32_t)k - (uint32_t)p) & 7U))));
                            extern uint32_t q;
                            if ((int32_t)((uint32_t)100U) < (int32_t)(((uint32_t)i << ((uint32_t)d & 7U)) >> ((uint32_t)a & 7U))) goto L5;
                            {
                                ((i)++, i = (uint8_t)(((((uint32_t)sizeof(d) | (uint32_t)z.c) << (((uint32_t)x ^ (uint32_t)sizeof(p)) & 7U)) & (uint32_t)d)));
                            }
                        }
                        L5: ;
                    }
                    break;
                default: ;
                    i += ((((uint32_t)255U) & ((uint32_t)z.b - (uint32_t)sizeof(i))) ^ (uint32_t)(((uint32_t)9U) <= (uint32_t)sizeof(q)));
            }
        }
        i *= (uint32_t)z.c;
    }
    acc = acc * 31U + (uint32_t)y;
    {
        z.c = (uint32_t)((((kr1((uint8_t)((uint32_t)z.c), (int16_t)(((uint32_t)9U)), (uint32_t)((uint32_t)y)) ^ (uint32_t)p) & (((uint32_t)17U) - (uint32_t)ga[((uint32_t)x) & 3])) | (uint32_t)((uint32_t)ga[(((uint32_t)0U)) & 3] != (uint32_t)d)));
        i *= (((((uint32_t)15U) << ((uint32_t)z.b & 7U)) ^ (uint32_t)((uint32_t)i >= (uint32_t)ga[((uint32_t)k) & 3])) - ((uint32_t)a << (((uint32_t)sizeof(d) >= (uint32_t)sizeof(y) ? (uint32_t)a : (uint32_t)k) & 7U)));
        uint16_t i = (uint16_t)(kr1((uint8_t)((((uint32_t)9U) * (uint32_t)sizeof(p))), (int16_t)((((uint32_t)1000U) > (uint32_t)sizeof(x) ? ((uint32_t)1000U) : (uint32_t)z.a)), (uint32_t)(((uint32_t)z.c & ((uint32_t)257U)))));
        {
            uint8_t w6 = 0;
            do {
                w6++;
                i &= (uint32_t)k;
                register TB d = (int16_t)((uint32_t)sizeof(x));
                {
                    if (((uint32_t)i & (((uint32_t)0U) | (uint32_t)i)) >= (uint32_t)sizeof(a)) {
                        acc = acc * 31U + ((((uint32_t)z.a + (uint32_t)k) & ((uint32_t)2U)) ? (uint32_t)(((uint32_t)(sizeof(ga) / sizeof(ga[0])) & ((uint32_t)100U))) : (uint32_t)(sizeof(ga) / sizeof(ga[0])));
                    } else {
                        acc = acc * 31U + (((f4((uint32_t)y, (uint32_t)z.b) < ((uint32_t)15U) ? (uint32_t)k : (uint32_t)z.c) << (((uint32_t)d ^ (uint32_t)ga[((uint32_t)d) & 3]) & 7U)) & (uint32_t)((int32_t)(uint32_t)q < (int32_t)((uint32_t)2U)));
                        d = (int16_t)((((((uint32_t)1000U) * (uint32_t)z.b) >> (((uint32_t)ga[(((uint32_t)5U)) & 3] + (uint32_t)sizeof(d)) & 7U)) + ((uint32_t)31U)));
                        i = (uint16_t)(((uint32_t)ga[((uint32_t)sizeof(d)) & 3] - ((((uint32_t)255U) << ((uint32_t)ga[((uint32_t)sizeof(p)) & 3] & 7U)) - ((uint32_t)i - (uint32_t)(sizeof(ga) / sizeof(ga[0]))))));
                    }
                    {
                        uint8_t w7 = 0;
                        do {
                            w7++;
                            i -= (((uint32_t)ga[(kr1((uint8_t)((uint32_t)x), (int16_t)((uint32_t)p), (uint32_t)((uint32_t)sizeof(i)))) & 3] ^ (uint32_t)k) == (uint32_t)y ? (uint32_t)sizeof(i) : (uint32_t)((uint32_t)ga[((uint32_t)ga[((uint32_t)k) & 3]) & 3] != (uint32_t)z.c));
                            extern int8_t d;
                        } while (w7 < 3);
                    }
                }
            } while (w6 < 3);
        }
    }
    return acc ^ (uint32_t)q;
}

static uint32_t f6(TA z)
{
    uint32_t acc = 75U;
    ((z)--, z = (uint8_t)((uint32_t)a));
    z = (uint8_t)((((uint32_t)z + (((uint32_t)255U) | (uint32_t)d)) << (((uint32_t)100U) & 7U)));
    z *= (uint32_t)((uint32_t)((uint32_t)p <= (uint32_t)ga[((uint32_t)ga[((uint32_t)sizeof(d)) & 3]) & 3]) < ((uint32_t)x != (uint32_t)sizeof(a) || ((uint32_t)q) != 0U ? (uint32_t)y : (uint32_t)x));
    return acc ^ (uint32_t)y;
}

static uint32_t f7(char r)
{
    uint32_t acc = 72U;
    {
        r ^= (uint32_t)((int32_t)(((uint32_t)100U) & (uint32_t)sizeof(a)) < (int32_t)((uint32_t)a ^ (uint32_t)p));
        if ((uint32_t)(((uint32_t)1000U) <= (uint32_t)i) < (((uint32_t)3U) - ((uint32_t)sizeof(d) ^ (uint32_t)y))) goto L8;
        {
            struct P p = { (uint8_t)(((uint32_t)sizeof(y) != (uint32_t)sizeof(k) ? ((uint32_t)31U) : ((uint32_t)257U))), (uint16_t)(((uint32_t)sizeof(y) > ((uint32_t)9U) ? (uint32_t)sizeof(y) : f4((uint32_t)k, (uint32_t)k))), ((uint32_t)sizeof(q) | ((uint32_t)3U)) };
            b_c(&r, (uint32_t)((uint32_t)sizeof(x) == (uint32_t)sizeof(i)));
            {
                {
                    acc = acc * 31U + ((((uint32_t)ga[((uint32_t)r) & 3] <= (uint32_t)ga[((uint32_t)p.a) & 3] ? (uint32_t)d : (uint32_t)k) & ((uint32_t)15U)) ? (uint32_t)((((uint32_t)4095U) & ((uint32_t)0U))) : ((uint32_t)((int32_t)(uint32_t)q < (int32_t)(uint32_t)sizeof(r)) >> (((uint32_t)sizeof(k) * (uint32_t)p.b) & 7U)));
                    if (((uint32_t)k << (((uint32_t)x - (uint32_t)a) & 7U)) != (uint32_t)((uint32_t)y != (uint32_t)(sizeof(ga) / sizeof(ga[0])) && (((uint32_t)0U)) != 0U)) goto L9;
                    {
                        {
                            r = (char)((uint32_t)x != (((uint32_t)sizeof(y) - (uint32_t)p.c) >> (((uint32_t)i - (uint32_t)ga[((uint32_t)sizeof(r)) & 3]) & 7U)) ? (uint32_t)ga[(((uint32_t)p.a + (uint32_t)i)) & 3] : (f1((uint32_t)x) << ((((uint32_t)9U) < (uint32_t)ga[((uint32_t)sizeof(i)) & 3] ? (uint32_t)sizeof(i) : (uint32_t)y) & 7U)));
                        }
                        p.a &= ((uint32_t)4095U);
                        r = (char)((((uint32_t)ga[(((uint32_t)31U)) & 3] & (uint32_t)sizeof(q)) >> ((uint32_t)((uint32_t)y != ((uint32_t)257U) && ((uint32_t)ga[(((uint32_t)255U)) & 3]) != 0U) & 7U)) > ((uint32_t)k > (uint32_t)sizeof(q) ? (uint32_t)p.b : ((uint32_t)ga[((uint32_t)q) & 3] + (uint32_t)i)) ? ((((uint32_t)y & (uint32_t)k) >> ((uint32_t)((uint32_t)x != ((uint32_t)255U) || ((uint32_t)p.b) != 0U) & 7U)) - ((uint32_t)i * (uint32_t)y)) : ((((uint32_t)p.a > (uint32_t)ga[((uint32_t)ga[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 3]) & 3] ? (uint32_t)ga[((uint32_t)p.b) & 3] : (uint32_t)p.a) & (((uint32_t)9U) - (uint32_t)i)) << ((uint32_t)((int32_t)(uint32_t)ga[((uint32_t)p.c) & 3] < (int32_t)(uint32_t)sizeof(k)) & 7U)));
                        for (TB d = 0; d < 2; d++) {
                            typedef uint16_t TA;
                            ++(r);
                            struct P j = { (uint8_t)(((uint32_t)d < (uint32_t)ga[((uint32_t)p.b) & 3] ? (uint32_t)k : ((uint32_t)31U))), (uint16_t)((uint32_t)(((uint32_t)p.b & ((uint32_t)257U)))), ((uint32_t)k - f6((uint32_t)sizeof(q))) };
                        }
                    }
                }
                L9: ;
                acc = acc * 31U + ((((uint32_t)4095U) - (((uint32_t)1U) * ((uint32_t)0U))) - (((uint32_t)p.a * (uint32_t)q) & ((uint32_t)d * ((uint32_t)0U))));
                acc = acc * 31U + (uint32_t)d;
                extern int8_t x;
                acc = acc * 31U + (uint32_t)(((uint32_t)4095U) < (((uint32_t)7U) ^ (uint32_t)sizeof(x)));
            }
        }
        if (((uint32_t)sizeof(y) > ((uint32_t)100U) ? (((uint32_t)2U) != (uint32_t)r && (((uint32_t)4095U)) != 0U ? (uint32_t)x : (uint32_t)y) : ((uint32_t)a & (uint32_t)sizeof(k))) > ((uint32_t)sizeof(d) >= ((uint32_t)0U) ? ((uint32_t)x << ((uint32_t)x & 7U)) : (uint32_t)r)) goto I10;
        {
            uint8_t b = (uint8_t)((uint32_t)k);
            acc += (uint32_t)b;
            I10: b = (uint8_t)(((uint32_t)15U));
            ++(b);
            b = (uint8_t)(((((uint32_t)5U) * ((uint32_t)q & (uint32_t)ga[((uint32_t)b) & 3])) + ((((uint32_t)2U) << (((uint32_t)100U) & 7U)) & ((uint32_t)q + (uint32_t)sizeof(d)))));
            {
                ((r)--, r = (char)(((((int32_t)(uint32_t)sizeof(k) < (int32_t)((uint32_t)255U) ? (uint32_t)sizeof(q) : ((uint32_t)1000U)) ^ ((uint32_t)k << ((uint32_t)b & 7U))) & (((uint32_t)ga[((uint32_t)ga[((uint32_t)sizeof(b)) & 3]) & 3] ^ (uint32_t)y) * (uint32_t)q))));
                extern char p;
                ((b)++, b = (uint8_t)((((uint32_t)((int32_t)(uint32_t)ga[((uint32_t)sizeof(y)) & 3] < (int32_t)(uint32_t)d) | (uint32_t)d) * ((uint32_t)(sizeof(ga) / sizeof(ga[0])) << (((uint32_t)sizeof(r) * (uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 7U)))));
                acc = acc * 31U + ((uint32_t)((((uint32_t)0U) & ((uint32_t)7U))) - ((uint32_t)ga[((uint32_t)b) & 3] | (uint32_t)((((uint32_t)1U) & ((uint32_t)15U)))));
                unsigned char x[2] = { (unsigned char)((uint32_t)5U) };
            }
        }
    }
    L8: ;
    unsigned char x = (unsigned char)(((((uint32_t)i & (uint32_t)d) & (uint32_t)((int32_t)(uint32_t)p < (int32_t)(uint32_t)(sizeof(ga) / sizeof(ga[0])))) + (uint32_t)((uint32_t)ga[((uint32_t)sizeof(i)) & 3] < (uint32_t)ga[((uint32_t)a) & 3])));
    x ^= (((uint32_t)(((uint32_t)x & ((uint32_t)2U))) - (uint32_t)a) - ((uint32_t)sizeof(d) != (uint32_t)k ? ((uint32_t)x | (uint32_t)sizeof(r)) : ((uint32_t)257U)));
    acc = acc * 31U + ((uint32_t)d << ((((uint32_t)sizeof(x) - (uint32_t)sizeof(i)) & ((uint32_t)sizeof(x) - (uint32_t)q)) & 7U));
    ++(x);
    ++(r);
    acc = acc * 31U + ((uint32_t)sizeof(k) & (((uint32_t)p * (uint32_t)sizeof(q)) * ((uint32_t)0U)));
    b_c(&r, (uint32_t)(sizeof(ga) / sizeof(ga[0])));
    return acc ^ (((uint32_t)257U) * ((uint32_t)p + (uint32_t)i));
}

static uint32_t f8(uint32_t z, int16_t a)
{
    uint32_t acc = 34U;
    {
        uint8_t w11 = 0;
        while (w11 < 4) {
            w11++;
            b_s16(&a, ((uint32_t)a - (uint32_t)ga[((uint32_t)ga[(((uint32_t)17U)) & 3]) & 3]));
        }
    }
    struct P k = { (uint8_t)(((uint32_t)sizeof(i) << ((uint32_t)sizeof(y) & 7U))), (uint16_t)(((uint32_t)sizeof(p) ^ ((uint32_t)100U))), ((uint32_t)a - (uint32_t)sizeof(q)) };
    acc = acc * 31U + (uint32_t)y;
    a = (int16_t)((((((uint32_t)3U) < (uint32_t)ga[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 3] ? f0() : ((uint32_t)100U)) << (((uint32_t)sizeof(y) * ((uint32_t)17U)) & 7U)) << (((((uint32_t)255U) & (uint32_t)sizeof(p)) | ((uint32_t)sizeof(y) + (uint32_t)d)) & 7U)));
    return acc ^ (uint32_t)((int32_t)(((uint32_t)4095U) * (uint32_t)sizeof(p)) < (int32_t)((uint32_t)i << ((uint32_t)q & 7U)));
}

int main(void)
{
    uint32_t k;
    for (k = 0U; k < 3U; k++) {
        pr(f0());
        pr(f1(k * 3U + 75U));
        pr(f2(k * 3U + 109U));
        pr(f3(k * 8U + 86U, k * 7U + 54U, k * 9U + 8U));
        pr(f4(k * 9U + 80U, k * 5U + 29U));
        pr(f5(k * 5U + 4U));
        pr(f6(k * 3U + 174U));
        pr(f7(k * 2U + 121U));
        pr(f8(k * 3U + 29U, k * 3U + 20U));
        pr(kr1((uint8_t)k, (int16_t)(k * 300), (uint32_t)5U));
        pr(va1(3U, k, k + 1U, k * 7U));
    }
    pr((uint32_t)y);
    pr((uint32_t)k);
    pr((uint32_t)x);
    pr((uint32_t)a);
    pr((uint32_t)p);
    pr((uint32_t)q);
    pr((uint32_t)i);
    pr((uint32_t)d);
    pr(ga[0] + ga[1] + ga[2] + ga[3]);
    pr(gp.a + gp.b + gp.c);
    return 0;
}
