#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>

typedef uint8_t TA;
typedef int16_t TB;
struct P { uint8_t a; uint16_t b; uint32_t c; };
uint32_t gh;
uint8_t d = (uint8_t)200u;
int16_t q = (int16_t)1234u;
unsigned char t = (unsigned char)5u;
int8_t j = (int8_t)1234u;
int16_t c = (int16_t)1234u;
int32_t r = (int32_t)77u;
char z = (char)77u;
char b = (char)0u;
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

static uint32_t f0(TA b)
{
    uint32_t acc = 58U;
    b |= ((uint32_t)c * (uint32_t)sizeof(z));
    {
        uint8_t *j = &b;
        acc = acc * 31U + ((kr1((uint8_t)(((uint32_t)3U)), (int16_t)((uint32_t)r), (uint32_t)((uint32_t)d)) * ((uint32_t)ga[((uint32_t)ga[((uint32_t)c) & 3]) & 3] << ((uint32_t)ga[((uint32_t)b) & 3] & 7U))) | ((uint32_t)7U));
        acc = acc * 31U + (uint32_t)((uint32_t)ga[((uint32_t)ga[(((uint32_t)9U)) & 3]) & 3] > (uint32_t)sizeof(t));
    }
    for (TA p = 0; p < 3; p++) {
        if (((uint32_t)t & ((uint32_t)255U))) {
            TA i[8] = { (uint8_t)((uint32_t)5U), (uint8_t)((uint32_t)17U), (uint8_t)((uint32_t)15U), (uint8_t)((uint32_t)4095U), (uint8_t)((uint32_t)17U), (uint8_t)((uint32_t)9U), (uint8_t)((uint32_t)255U), (uint8_t)((uint32_t)7U) };
        } else {
            b = (uint8_t)(((((uint32_t)r + (uint32_t)sizeof(j)) * (uint32_t)((uint32_t)z == (uint32_t)sizeof(j))) | (uint32_t)r));
            acc = acc * 31U + ((((uint32_t)sizeof(z) + (uint32_t)sizeof(d)) >> (((uint32_t)sizeof(r) << (((uint32_t)7U) & 7U)) & 7U)) + (uint32_t)sizeof(c));
            b_u8(&b, ((uint32_t)sizeof(r) - (uint32_t)b));
        }
    }
    {
        acc = acc * 31U + (uint32_t)((int32_t)(uint32_t)j < (int32_t)((uint32_t)t + (uint32_t)sizeof(c)));
    }
    {
        uint8_t w1 = 0;
        while (w1 < 4) {
            w1++;
            unsigned char k = (unsigned char)((uint32_t)j);
            extern int16_t q;
            {
                b = (uint8_t)((uint32_t)(((kr1((uint8_t)(((uint32_t)4095U)), (int16_t)(((uint32_t)7U)), (uint32_t)((uint32_t)(sizeof(ga) / sizeof(ga[0])))) & ((uint32_t)255U)) ? (uint32_t)sizeof(q) : (uint32_t)(sizeof(ga) / sizeof(ga[0]))) >= (uint32_t)z));
                typedef int8_t TB;
                if ((((((uint32_t)1000U) < (uint32_t)k ? (uint32_t)sizeof(r) : (uint32_t)t) >> ((uint32_t)j & 7U)) & ((uint32_t)255U))) goto L2;
                {
                    acc = acc * 31U + (((uint32_t)k * (kr1((uint8_t)(((uint32_t)9U)), (int16_t)((uint32_t)k), (uint32_t)(((uint32_t)257U))) > (uint32_t)b ? (uint32_t)z : (uint32_t)k)) & ((uint32_t)r < (uint32_t)sizeof(z) ? (uint32_t)sizeof(z) : (uint32_t)sizeof(k)));
                }
            }
            L2: ;
            {
                if ((int32_t)(uint32_t)d < (int32_t)(kr1((uint8_t)((uint32_t)sizeof(k)), (int16_t)((uint32_t)b), (uint32_t)((uint32_t)sizeof(j))) * ((uint32_t)sizeof(t) & ((uint32_t)2U)))) {
                    b = (uint8_t)((uint32_t)z);
                } else {
                    k <<= 0;
                }
                if ((((((uint32_t)ga[(((uint32_t)0U)) & 3] & ((uint32_t)9U)) ? (uint32_t)t : (uint32_t)r) * ((uint32_t)sizeof(k) * (uint32_t)sizeof(j))) & ((uint32_t)0U))) return (((kr1((uint8_t)((uint32_t)sizeof(q)), (int16_t)((uint32_t)sizeof(c)), (uint32_t)((uint32_t)b)) & ((uint32_t)15U)) & ((uint32_t)k >> ((uint32_t)d & 7U))) + (((uint32_t)b & ((uint32_t)255U)) + (((uint32_t)257U) - ((uint32_t)31U))));
            }
        }
    }
    b = (uint8_t)((((uint32_t)r << (kr1((uint8_t)((uint32_t)q), (int16_t)((uint32_t)b), (uint32_t)((uint32_t)d)) & 7U)) + (uint32_t)sizeof(q)) < (((uint32_t)j >> (((uint32_t)0U) & 7U)) & ((uint32_t)c * (uint32_t)b)) ? (uint32_t)d : (uint32_t)t);
    acc = acc * 31U + (((uint32_t)sizeof(t) & ((uint32_t)sizeof(d) + (uint32_t)d)) * (uint32_t)r);
    extern uint8_t d;
    return acc ^ (uint32_t)sizeof(r);
}

static uint32_t f1(int32_t c)
{
    uint32_t acc = 49U;
    b_s32(&c, ((uint32_t)q & (uint32_t)t));
    TB a = (int16_t)((((uint32_t)sizeof(b) >> ((uint32_t)j & 7U)) != ((uint32_t)t + (uint32_t)sizeof(q)) && (((uint32_t)z & (uint32_t)d)) != 0U ? ((uint32_t)sizeof(q) - ((uint32_t)sizeof(z) != (uint32_t)b || ((uint32_t)t) != 0U ? (uint32_t)r : ((uint32_t)15U))) : (((uint32_t)q << ((uint32_t)r & 7U)) + (((uint32_t)5U) | (uint32_t)z))));
    ((a)++, a = (int16_t)(((uint32_t)sizeof(q) - ((((uint32_t)sizeof(a) & ((uint32_t)1000U)) ? (uint32_t)r : (uint32_t)sizeof(d)) & ((uint32_t)c ^ (uint32_t)sizeof(j))))));
    for (TA b = 0; b < 1; b++) {
        acc = acc * 31U + (((uint32_t)q | (uint32_t)a) + ((uint32_t)(((uint32_t)sizeof(b) & ((uint32_t)100U))) ^ (f0((uint32_t)a) * (uint32_t)sizeof(b))));
        register TA t = (uint8_t)((((kr1((uint8_t)((uint32_t)b), (int16_t)((uint32_t)j), (uint32_t)(((uint32_t)257U))) * (uint32_t)r) << ((uint32_t)z & 7U)) << ((((uint32_t)ga[((uint32_t)sizeof(c)) & 3] << ((uint32_t)d & 7U)) >> ((((uint32_t)j & ((uint32_t)7U)) ? (uint32_t)sizeof(j) : (uint32_t)c) & 7U)) & 7U)));
        unsigned char p = (unsigned char)(((((uint32_t)sizeof(r) < ((uint32_t)17U) ? f0((uint32_t)c) : (uint32_t)d) & ((int32_t)(uint32_t)q < (int32_t)(uint32_t)j ? ((uint32_t)255U) : (uint32_t)t)) | (((uint32_t)t & ((uint32_t)15U)) - ((((uint32_t)3U) & ((uint32_t)15U)) ? (uint32_t)r : (uint32_t)ga[(((uint32_t)100U)) & 3]))));
    }
    c = (int32_t)(((((uint32_t)z <= (uint32_t)sizeof(a) ? (uint32_t)(sizeof(ga) / sizeof(ga[0])) : (uint32_t)j) & ((uint32_t)sizeof(a) * ((uint32_t)9U))) & ((uint32_t)2U)) ? ((uint32_t)sizeof(a) + (uint32_t)q) : ((((uint32_t)sizeof(d) - (uint32_t)b) | (((uint32_t)sizeof(j) & ((uint32_t)1U)) ? (uint32_t)sizeof(j) : (uint32_t)z)) - (((uint32_t)(sizeof(ga) / sizeof(ga[0])) != (uint32_t)b || ((uint32_t)t) != 0U ? (uint32_t)sizeof(q) : (uint32_t)ga[((uint32_t)sizeof(z)) & 3]) >> (((uint32_t)sizeof(r) | (uint32_t)sizeof(r)) & 7U))));
    c = (int32_t)(((uint32_t)d | (uint32_t)((uint32_t)sizeof(a) != (uint32_t)sizeof(t) && ((uint32_t)z) != 0U)) != (uint32_t)b || (((uint32_t)15U)) != 0U ? (uint32_t)(sizeof(ga) / sizeof(ga[0])) : ((int32_t)((uint32_t)sizeof(r) & (uint32_t)sizeof(a)) < (int32_t)(uint32_t)t ? (uint32_t)(((uint32_t)sizeof(c) & ((uint32_t)17U))) : ((uint32_t)r & ((uint32_t)sizeof(r) << ((uint32_t)z & 7U)))));
    enum { r = 38, y = 17 };
    return acc ^ (uint32_t)sizeof(t);
}

static uint32_t f2(uint16_t c, int8_t d)
{
    uint32_t acc = 66U;
    c = (uint16_t)((int32_t)(uint32_t)ga[((uint32_t)sizeof(b)) & 3] < (int32_t)(((uint32_t)q ^ (uint32_t)r) | (uint32_t)t) ? (((uint32_t)ga[((uint32_t)j) & 3] != (uint32_t)r || ((uint32_t)ga[((uint32_t)z) & 3]) != 0U ? ((uint32_t)d >> ((uint32_t)ga[(((uint32_t)100U)) & 3] & 7U)) : ((uint32_t)sizeof(b) >= ((uint32_t)31U) ? (uint32_t)t : (uint32_t)sizeof(j))) >> ((uint32_t)sizeof(b) & 7U)) : (uint32_t)ga[((uint32_t)ga[(((uint32_t)4095U)) & 3]) & 3]);
    c = (uint16_t)((uint32_t)(((uint32_t)31U) < (uint32_t)(sizeof(ga) / sizeof(ga[0]))) == (uint32_t)((uint32_t)c >= (uint32_t)d) ? (uint32_t)((f1((uint32_t)r) & ((uint32_t)5U)) != ((uint32_t)ga[((uint32_t)sizeof(j)) & 3] - ((uint32_t)255U)) || (((uint32_t)z & ((uint32_t)17U))) != 0U) : (((uint32_t)0U) & (uint32_t)((uint32_t)q != (uint32_t)(sizeof(ga) / sizeof(ga[0])))));
    d = (int8_t)(((((uint32_t)ga[((uint32_t)sizeof(q)) & 3] * (uint32_t)z) - (uint32_t)c) & ((uint32_t)100U)) ? (uint32_t)((uint32_t)(((uint32_t)ga[(((uint32_t)1U)) & 3] & ((uint32_t)9U))) != ((uint32_t)z & (uint32_t)c) && (((uint32_t)4095U)) != 0U) : (uint32_t)sizeof(b));
    {
        uint8_t w3 = 0;
        while (w3 < 2) {
            w3++;
            typedef uint32_t TA;
            typedef int8_t TB;
            c = (uint16_t)(((int32_t)(uint32_t)t < (int32_t)((uint32_t)sizeof(z) | f0((uint32_t)sizeof(j))) ? (uint32_t)(((uint32_t)5U) < (uint32_t)q) : (uint32_t)sizeof(j)));
        }
    }
    int16_t t[2] = { (int16_t)((uint32_t)255U) };
    d = (int8_t)((int32_t)((((uint32_t)257U) & ((uint32_t)4095U)) - (uint32_t)z) < (int32_t)(((uint32_t)c ^ ((uint32_t)17U)) - ((int32_t)((uint32_t)100U) < (int32_t)(uint32_t)b ? (uint32_t)d : (uint32_t)z)) ? ((((uint32_t)sizeof(q) + (uint32_t)sizeof(q)) ^ (uint32_t)(((uint32_t)sizeof(c) & ((uint32_t)1U)))) + (((uint32_t)sizeof(q) + (uint32_t)b) + (((uint32_t)4095U) ^ (uint32_t)b))) : (uint32_t)t[(((uint32_t)sizeof(q) + (uint32_t)d)) & 1]);
    return acc ^ ((uint32_t)q | ((uint32_t)((uint32_t)(sizeof(t) / sizeof(t[0])) != (uint32_t)r || ((uint32_t)q) != 0U) & ((uint32_t)sizeof(j) - (uint32_t)sizeof(r))));
}

static uint32_t f3(int8_t n)
{
    uint32_t acc = 31U;
    n = (int8_t)((int32_t)(uint32_t)j < (int32_t)((uint32_t)ga[((uint32_t)j) & 3] * ((uint32_t)c & (uint32_t)r)) ? (((((uint32_t)sizeof(t) & ((uint32_t)31U)) ? ((uint32_t)1000U) : (uint32_t)q) | f0((uint32_t)sizeof(d))) & (((int32_t)(uint32_t)sizeof(t) < (int32_t)(uint32_t)ga[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 3] ? (uint32_t)ga[(((uint32_t)15U)) & 3] : (uint32_t)c) & (uint32_t)j)) : (((uint32_t)100U) >> ((((uint32_t)ga[((uint32_t)r) & 3] ^ ((uint32_t)31U)) >> ((uint32_t)sizeof(n) & 7U)) & 7U)));
    int8_t *t = &n;
    acc = acc * 31U + (((int32_t)(uint32_t)*t < (int32_t)(uint32_t)*t ? (uint32_t)b : (((uint32_t)7U) != (uint32_t)c ? (uint32_t)sizeof(d) : (uint32_t)ga[((uint32_t)sizeof(n)) & 3])) - (((uint32_t)c - (uint32_t)sizeof(d)) ^ (((uint32_t)9U) * f1((uint32_t)*t))));
    (n)--;
    TB r = (int16_t)(sizeof(r) + (uint32_t)(((uint32_t)3U) != (uint32_t)sizeof(c) && ((uint32_t)sizeof(b)) != 0U));
    uint8_t j[4] = { (uint8_t)((uint32_t)2U) };
    r *= (uint32_t)ga[((uint32_t)(((uint32_t)j[(kr1((uint8_t)((uint32_t)r), (int16_t)((uint32_t)b), (uint32_t)(((uint32_t)3U)))) & 3] & ((uint32_t)15U)))) & 3];
    extern int16_t c;
    return acc ^ ((((uint32_t)(sizeof(j) / sizeof(j[0])) >> ((uint32_t)(sizeof(j) / sizeof(j[0])) & 7U)) >> ((uint32_t)(((uint32_t)b & ((uint32_t)2U))) & 7U)) << ((uint32_t)d & 7U));
}

static uint32_t f4(unsigned char b, int8_t j)
{
    uint32_t acc = 46U;
    b &= (uint32_t)((int32_t)((uint32_t)d | (uint32_t)j) < (int32_t)(uint32_t)sizeof(r));
    b -= ((uint32_t)((uint32_t)t == (uint32_t)t) + (uint32_t)(((uint32_t)17U) != (uint32_t)ga[(((uint32_t)5U)) & 3] || ((uint32_t)z) != 0U));
    ((b)--, b = (unsigned char)((((uint32_t)t ^ ((uint32_t)31U)) * (uint32_t)((uint32_t)sizeof(c) < (uint32_t)ga[((uint32_t)z) & 3]))));
    struct P t = { (uint8_t)((uint32_t)ga[((uint32_t)q) & 3]), (uint16_t)(kr1((uint8_t)((uint32_t)q), (int16_t)((uint32_t)q), (uint32_t)((uint32_t)sizeof(d)))), (uint32_t)sizeof(j) };
    j = (int8_t)((((uint32_t)ga[((uint32_t)d) & 3] ^ ((uint32_t)255U)) < (((uint32_t)2U) - (uint32_t)q) ? (((uint32_t)ga[(((uint32_t)2U)) & 3] + (uint32_t)z) + ((uint32_t)c + ((uint32_t)7U))) : (uint32_t)t.c));
    j = (int8_t)((uint32_t)((uint32_t)d == (uint32_t)j));
    return acc ^ ((((uint32_t)r + ((uint32_t)1U)) - (uint32_t)(sizeof(ga) / sizeof(ga[0]))) >> ((((uint32_t)t.b ^ (uint32_t)c) & ((uint32_t)q ^ (uint32_t)t.c)) & 7U));
}

static uint32_t f5(unsigned char c, uint16_t z)
{
    uint32_t acc = 27U;
    b_u8(&c, ((uint32_t)r + (uint32_t)sizeof(z)));
    struct P b = { (uint8_t)(((uint32_t)r & (uint32_t)z)), (uint16_t)((((uint32_t)15U) | (uint32_t)r)), ((uint32_t)(sizeof(ga) / sizeof(ga[0])) * f3((uint32_t)d)) };
    b.c = (uint32_t)((((uint32_t)((uint32_t)(sizeof(ga) / sizeof(ga[0])) >= (uint32_t)b.c) & ((uint32_t)17U)) ? (uint32_t)((uint32_t)(sizeof(ga) / sizeof(ga[0])) <= (uint32_t)z) : ((uint32_t)b.c >> (((uint32_t)ga[((uint32_t)b.b) & 3] ^ (uint32_t)sizeof(t)) & 7U))));
    {
        --(c);
        acc = acc * 31U + (((((uint32_t)7U) + (uint32_t)(sizeof(ga) / sizeof(ga[0]))) * (uint32_t)b.c) | (((uint32_t)1U) << (((uint32_t)3U) & 7U)));
        {
            {
                for (char c = 0; c < 3; c++) {
                    z -= ((uint32_t)((uint32_t)b.a >= (uint32_t)j) - ((uint32_t)t == (uint32_t)ga[((uint32_t)b.b) & 3] ? ((uint32_t)j - ((uint32_t)1000U)) : (uint32_t)q));
                }
                {
                    uint8_t w4 = 0;
                    while (w4 < 4) {
                        w4++;
                        if ((((uint32_t)r ^ (uint32_t)j) << (((uint32_t)ga[((uint32_t)sizeof(j)) & 3] ^ (uint32_t)ga[((uint32_t)b.a) & 3]) & 7U)) < (((uint32_t)j << (f3((uint32_t)d) & 7U)) ^ ((uint32_t)100U))) continue;
                        acc = acc * 31U + (((uint32_t)ga[((uint32_t)j) & 3] >> ((uint32_t)z & 7U)) * ((kr1((uint8_t)((uint32_t)b.a), (int16_t)(((uint32_t)1000U)), (uint32_t)((uint32_t)z)) << ((uint32_t)r & 7U)) << (((uint32_t)sizeof(q) - ((uint32_t)100U)) & 7U)));
                        (c)--;
                        if (((uint32_t)((uint32_t)r != f1((uint32_t)d) || ((uint32_t)c) != 0U) | ((uint32_t)z << ((uint32_t)z & 7U))) < (uint32_t)sizeof(r)) break;
                    }
                }
                {
                    z = (uint16_t)((uint32_t)b.b > (((uint32_t)z & ((uint32_t)17U)) & (uint32_t)(((uint32_t)r & ((uint32_t)4095U)))) ? (uint32_t)sizeof(z) : ((uint32_t)b.c - (((uint32_t)q + ((uint32_t)7U)) + ((uint32_t)b.c << (((uint32_t)2U) & 7U)))));
                    (z)--;
                    if ((uint32_t)t >= ((uint32_t)j - (uint32_t)t)) goto L5;
                    {
                        c = (unsigned char)(((((uint32_t)q | (uint32_t)b.c) | ((uint32_t)sizeof(r) | (uint32_t)t)) & ((uint32_t)100U)) ? (uint32_t)(((uint32_t)d ^ (uint32_t)ga[(((uint32_t)1000U)) & 3]) != (uint32_t)((uint32_t)sizeof(z) != (uint32_t)d && ((uint32_t)sizeof(c)) != 0U) && (((uint32_t)d * ((uint32_t)0U))) != 0U) : (uint32_t)((uint32_t)t > (uint32_t)(((uint32_t)4095U) < (uint32_t)b.a)));
                        z = (uint16_t)(((uint32_t)(((uint32_t)b.c & ((uint32_t)4095U))) > (uint32_t)sizeof(q) ? (uint32_t)(((uint32_t)d & ((uint32_t)1U))) : ((uint32_t)r << ((f2((uint32_t)z, (uint32_t)c) << ((uint32_t)ga[(((uint32_t)255U)) & 3] & 7U)) & 7U))));
                        c = (unsigned char)((((uint32_t)ga[((uint32_t)ga[(((uint32_t)9U)) & 3]) & 3] ^ (uint32_t)ga[(((uint32_t)9U)) & 3]) >> (((uint32_t)sizeof(c) & (uint32_t)b.b) & 7U)) > ((int32_t)(uint32_t)z < (int32_t)(uint32_t)r ? (uint32_t)((int32_t)(uint32_t)ga[((uint32_t)sizeof(t)) & 3] < (int32_t)(uint32_t)sizeof(z)) : ((uint32_t)r - (uint32_t)b.a)) ? ((uint32_t)b.a <= (uint32_t)t ? (uint32_t)sizeof(c) : ((uint32_t)((int32_t)(uint32_t)ga[((uint32_t)sizeof(d)) & 3] < (int32_t)((uint32_t)5U)) | (uint32_t)ga[((uint32_t)r) & 3])) : (uint32_t)ga[(((uint32_t)sizeof(q) == (uint32_t)b.b ? (uint32_t)d : (uint32_t)ga[((uint32_t)b.c) & 3])) & 3]);
                        c = (unsigned char)((uint32_t)t);
                    }
                    z = (uint16_t)((uint32_t)r);
                }
                L5: ;
                {
                    uint16_t *k = ga;
                    c = (unsigned char)((((uint32_t)d >> ((((uint32_t)15U) * ((uint32_t)1U)) & 7U)) - ((((uint32_t)4095U) | (uint32_t)sizeof(z)) & ((uint32_t)0U))));
                    if ((uint32_t)sizeof(q) < ((((uint32_t)257U) + (uint32_t)c) << ((uint32_t)sizeof(q) & 7U))) goto L6;
                    {
                        const int16_t b = (int16_t)((((uint32_t)q * (uint32_t)j) > ((uint32_t)d ^ ((uint32_t)257U)) ? (((uint32_t)c << ((uint32_t)d & 7U)) | ((uint32_t)(sizeof(ga) / sizeof(ga[0])) != f0(((uint32_t)257U)) ? (uint32_t)t : (uint32_t)ga[((uint32_t)sizeof(d)) & 3])) : ((uint32_t)k[((uint32_t)sizeof(q)) & 3] >= (uint32_t)ga[(((uint32_t)15U)) & 3] ? (((uint32_t)3U) + ((uint32_t)1U)) : ((uint32_t)sizeof(t) & ((uint32_t)17U)))));
                        acc = acc * 31U + ((uint32_t)(((uint32_t)t & ((uint32_t)100U))) + ((uint32_t)2U));
                    }
                    c = (unsigned char)((uint32_t)c);
                }
                L6: ;
                if ((uint32_t)((int32_t)f0(((uint32_t)17U)) < (int32_t)((uint32_t)31U)) <= ((uint32_t)ga[((uint32_t)b.c) & 3] ^ ((uint32_t)sizeof(t) + (uint32_t)sizeof(t)))) {
                    c += (uint32_t)(((uint32_t)d != (uint32_t)z || ((uint32_t)(sizeof(ga) / sizeof(ga[0]))) != 0U ? (uint32_t)b.a : (uint32_t)sizeof(j)) > ((uint32_t)q ^ ((uint32_t)9U)));
                    struct P r = { (uint8_t)((uint32_t)((uint32_t)z < ((uint32_t)31U))), (uint16_t)((((uint32_t)1U) * (uint32_t)b.a)), ((uint32_t)q - (uint32_t)ga[((uint32_t)ga[((uint32_t)b.a) & 3]) & 3]) };
                    struct P d = { (uint8_t)((uint32_t)((uint32_t)q != (uint32_t)ga[(((uint32_t)255U)) & 3] && (((uint32_t)3U)) != 0U)), (uint16_t)((uint32_t)b.b), ((uint32_t)ga[((uint32_t)q) & 3] >> ((uint32_t)c & 7U)) };
                    acc = acc * 31U + (((uint32_t)z > (uint32_t)t ? ((uint32_t)z ^ ((uint32_t)7U)) : ((uint32_t)sizeof(c) <= (uint32_t)j ? kr1((uint8_t)((uint32_t)c), (int16_t)((uint32_t)d.a), (uint32_t)((uint32_t)q)) : (uint32_t)q)) >> ((uint32_t)((uint32_t)t != (uint32_t)ga[((uint32_t)ga[((uint32_t)j) & 3]) & 3]) & 7U));
                } else {
                    c = (unsigned char)((uint32_t)((int32_t)((uint32_t)(sizeof(ga) / sizeof(ga[0])) + (uint32_t)ga[(((uint32_t)255U)) & 3]) < (int32_t)(((uint32_t)17U) >> (((uint32_t)15U) & 7U))));
                }
            }
        }
        int32_t q = (int32_t)((((uint32_t)9U) << ((((uint32_t)b.b & (uint32_t)ga[((uint32_t)sizeof(j)) & 3]) * (((uint32_t)3U) * (uint32_t)(sizeof(ga) / sizeof(ga[0])))) & 7U)));
    }
    ((b.c)--, c = (unsigned char)(((((uint32_t)0U) - (uint32_t)j) << (((uint32_t)z == (uint32_t)z ? (uint32_t)r : (uint32_t)(((uint32_t)2U) == (uint32_t)ga[((uint32_t)j) & 3])) & 7U))));
    return acc ^ (((uint32_t)q & (((uint32_t)255U) | (uint32_t)c)) ^ f0((uint32_t)t));
}

static uint32_t f6(void)
{
    uint32_t acc = 10U;
    for (TB b = 0; b < 2; b++) {
        {
            uint8_t w7 = 0;
            while (w7 < 2) {
                w7++;
                {
                }
            }
        }
    }
    if ((int32_t)((uint32_t)sizeof(q) & (((uint32_t)9U) * f5(((uint32_t)17U), (uint32_t)ga[((uint32_t)sizeof(c)) & 3]))) < (int32_t)((uint32_t)((uint32_t)ga[((uint32_t)sizeof(r)) & 3] >= (uint32_t)j) | (uint32_t)(sizeof(ga) / sizeof(ga[0])))) {
        acc = acc * 31U + (((((uint32_t)2U) | ((uint32_t)100U)) ^ ((uint32_t)sizeof(r) - (uint32_t)d)) * ((uint32_t)sizeof(b) - ((uint32_t)sizeof(d) + (uint32_t)c)));
    } else {
        int16_t k[4U + ((((uint32_t)sizeof(t) + (uint32_t)j)) & 3U)];
        for (uint32_t vi = 0U; vi < 4U; vi++) k[vi] = (int16_t)(((uint32_t)sizeof(c) - (uint32_t)sizeof(q)));
        {
            uint8_t w8 = 0;
            while (w8 < 2) {
                w8++;
                struct P { uint8_t a; uint16_t b; uint32_t c; uint8_t d; };
                int8_t j = (int8_t)(f2(((uint32_t)sizeof(r) - ((uint32_t)9U)), (uint32_t)ga[((uint32_t)ga[((uint32_t)c) & 3]) & 3]));
                switch ((((uint32_t)z - (uint32_t)sizeof(b))) & 3U) {
                    TB t;
                    case 3: ;
                        t = (int16_t)((uint32_t)(((uint32_t)d & ((uint32_t)17U))));
                        int16_t s9 = (int16_t)((((uint32_t)0U) - (uint32_t)ga[((uint32_t)sizeof(b)) & 3]));
                        s9 = (int16_t)((uint32_t)s9 + 1U);
                        acc += (uint32_t)s9;
                        {
                            {
                                ((t)++, t = (int16_t)((((uint32_t)3U) ^ (((uint32_t)3U) + (uint32_t)ga[((uint32_t)sizeof(q)) & 3]))));
                                if ((int32_t)((uint32_t)17U) < (int32_t)((f3((uint32_t)t) & (uint32_t)d) | ((uint32_t)t != (uint32_t)(sizeof(ga) / sizeof(ga[0])) ? (uint32_t)ga[((uint32_t)z) & 3] : (uint32_t)ga[(((uint32_t)2U)) & 3]))) goto L10;
                                {
                                    uint16_t x[8] = { (uint16_t)((uint32_t)1U), (uint16_t)((uint32_t)31U), (uint16_t)((uint32_t)1U), (uint16_t)((uint32_t)1U), (uint16_t)((uint32_t)4095U), (uint16_t)((uint32_t)7U), (uint16_t)((uint32_t)0U), (uint16_t)((uint32_t)2U) };
                                    j = (int8_t)((uint32_t)r < (((int32_t)(uint32_t)q < (int32_t)((uint32_t)257U) ? (uint32_t)x[((uint32_t)q) & 7] : (uint32_t)t) | (uint32_t)((((uint32_t)4095U) & ((uint32_t)4095U)))) ? ((uint32_t)5U) : ((uint32_t)0U));
                                    int8_t n = (int8_t)(((((uint32_t)b <= (uint32_t)sizeof(d) ? ((uint32_t)17U) : (uint32_t)(sizeof(x) / sizeof(x[0]))) - ((uint32_t)x[((uint32_t)q) & 7] != (uint32_t)j && (((uint32_t)4095U)) != 0U ? (uint32_t)x[((uint32_t)x[(((uint32_t)2U)) & 7]) & 7] : (uint32_t)x[(((uint32_t)31U)) & 7])) - ((uint32_t)q <= (uint32_t)r ? ((uint32_t)d & (uint32_t)j) : ((uint32_t)sizeof(q) << ((uint32_t)z & 7U)))));
                                    x[((((uint32_t)5U) ^ (uint32_t)x[((uint32_t)sizeof(r)) & 7])) & 7] = (uint16_t)(((((uint32_t)j << ((uint32_t)d & 7U)) - ((uint32_t)z ^ (uint32_t)(sizeof(x) / sizeof(x[0])))) - (((uint32_t)z * (uint32_t)n) ^ ((uint32_t)n | (uint32_t)t))));
                                    ((n)--, n = (int8_t)(((((uint32_t)t ^ (uint32_t)sizeof(j)) - ((uint32_t)x[(((uint32_t)255U)) & 7] + (uint32_t)(sizeof(x) / sizeof(x[0])))) << ((((uint32_t)sizeof(d) ^ (uint32_t)n) * ((uint32_t)t ^ (uint32_t)t)) & 7U))));
                                }
                                register TB d = (int16_t)(((((uint32_t)sizeof(j) >= (uint32_t)sizeof(j) ? (uint32_t)z : ((uint32_t)7U)) + f2((uint32_t)sizeof(c), (uint32_t)b)) + (((uint32_t)j * (uint32_t)sizeof(t)) + ((uint32_t)ga[(((uint32_t)255U)) & 3] << (((uint32_t)257U) & 7U)))));
                                d += (uint32_t)r;
                            }
                            L10: ;
                            j = (int8_t)((((uint32_t)sizeof(d) + f3((uint32_t)c)) & (uint32_t)ga[((uint32_t)d) & 3]) != (uint32_t)t || ((uint32_t)t) != 0U ? ((((uint32_t)d + (uint32_t)c) - (uint32_t)ga[(((uint32_t)5U)) & 3]) * ((((uint32_t)31U) & (uint32_t)c) - ((uint32_t)9U))) : (uint32_t)((((uint32_t)d & (uint32_t)c) & ((uint32_t)257U))));
                            (t)--;
                        }
                    case 0: ;
                        t = (int16_t)((((uint32_t)255U) - (uint32_t)sizeof(j)));
                        char s11 = (char)((uint32_t)z);
                        s11 = (char)((uint32_t)s11 + 1U);
                        acc += (uint32_t)s11;
                        {
                            if ((f0(((uint32_t)2U)) != (uint32_t)sizeof(c) || ((uint32_t)q) != 0U ? (uint32_t)sizeof(r) : (uint32_t)sizeof(q)) < (((uint32_t)z | (uint32_t)sizeof(d)) ^ ((uint32_t)257U))) {
                                j |= ((uint32_t)((((uint32_t)31U) & ((uint32_t)3U))) + (((uint32_t)r ^ (uint32_t)j) ^ ((uint32_t)sizeof(q) ^ (uint32_t)c)));
                                extern char b;
                            } else {
                                t = (int16_t)((uint32_t)r <= (((uint32_t)t & (uint32_t)b) << (((uint32_t)z - (uint32_t)r) & 7U)) ? (((uint32_t)sizeof(d) >> ((uint32_t)ga[((uint32_t)d) & 3] & 7U)) != (((uint32_t)3U) * (uint32_t)sizeof(j)) || (((uint32_t)sizeof(c) << ((uint32_t)ga[((uint32_t)d) & 3] & 7U))) != 0U ? (((uint32_t)sizeof(c) * (uint32_t)ga[((uint32_t)t) & 3]) | (((uint32_t)255U) + (uint32_t)b)) : (((uint32_t)ga[((uint32_t)sizeof(c)) & 3] & ((uint32_t)5U)) * ((uint32_t)ga[(((uint32_t)17U)) & 3] & (uint32_t)(sizeof(ga) / sizeof(ga[0]))))) : (((uint32_t)(sizeof(ga) / sizeof(ga[0])) * ((uint32_t)c * ((uint32_t)17U))) - (((uint32_t)sizeof(t) * (uint32_t)b) * (((uint32_t)3U) & (uint32_t)sizeof(q)))));
                                t = (int16_t)((((uint32_t)d << (f3((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 7U)) & ((uint32_t)sizeof(b) << (((uint32_t)7U) & 7U))) <= (((uint32_t)ga[(((uint32_t)1000U)) & 3] << ((uint32_t)t & 7U)) | (uint32_t)(((uint32_t)c & ((uint32_t)2U)))) ? (((uint32_t)q != (uint32_t)b || ((uint32_t)ga[((uint32_t)c) & 3]) != 0U ? (uint32_t)(((uint32_t)1000U) == (uint32_t)sizeof(j)) : ((uint32_t)t & (uint32_t)r)) & (uint32_t)((int32_t)(uint32_t)c < (int32_t)(uint32_t)ga[((uint32_t)t) & 3])) : (uint32_t)((((uint32_t)d & ((uint32_t)5U)) & ((uint32_t)2U))));
                                j &= (uint32_t)r;
                            }
                            acc = acc * 31U + (uint32_t)j;
                        }
                        break;
                    case 2: ;
                        t = (int16_t)(((uint32_t)(sizeof(ga) / sizeof(ga[0])) >> (((uint32_t)255U) & 7U)));
                        unsigned char s12 = (unsigned char)((((uint32_t)z & ((uint32_t)255U)) ? (uint32_t)sizeof(t) : (uint32_t)t));
                        s12 = (unsigned char)((uint32_t)s12 + 1U);
                        acc += (uint32_t)s12;
                        {
                            acc = acc * 31U + (uint32_t)sizeof(b);
                        }
                        break;
                    case 1: ;
                        t = (int16_t)((uint32_t)d);
                        {
                            for (unsigned char c = 0; c < 3; c++) {
                                ++(t);
                            }
                            {
                                struct P a = { (uint8_t)((uint32_t)sizeof(j)), (uint16_t)(((uint32_t)j * (uint32_t)q)), (uint32_t)j, 7 };
                                if (((uint32_t)r & ((uint32_t)31U))) goto L13;
                                {
                                    unsigned char j[4] = { (unsigned char)((uint32_t)100U) };
                                }
                            }
                            L13: ;
                        }
                        break;
                    default: ;
                        t = (int16_t)((uint32_t)z);
                        j ^= (uint32_t)c;
                }
            }
        }
        k[(((uint32_t)sizeof(q) << (f3((uint32_t)b) & 7U))) & 3] = (int16_t)((int32_t)(((uint32_t)sizeof(r) & ((uint32_t)1U)) ? (uint32_t)ga[((uint32_t)sizeof(b)) & 3] : ((uint32_t)ga[((uint32_t)c) & 3] - (uint32_t)ga[((uint32_t)sizeof(c)) & 3])) < (int32_t)((uint32_t)r != (uint32_t)sizeof(t) ? ((uint32_t)sizeof(b) >> ((uint32_t)c & 7U)) : ((uint32_t)ga[((uint32_t)j) & 3] | (uint32_t)sizeof(j))) ? (uint32_t)((int32_t)((uint32_t)sizeof(j) <= (uint32_t)c ? (uint32_t)sizeof(j) : (uint32_t)b) < (int32_t)((uint32_t)b + ((uint32_t)17U))) : ((((uint32_t)(sizeof(ga) / sizeof(ga[0])) + (uint32_t)t) | ((uint32_t)q ^ ((uint32_t)15U))) + ((uint32_t)(((uint32_t)sizeof(b) & ((uint32_t)0U))) | ((uint32_t)z ^ ((uint32_t)255U)))));
    }
    acc = acc * 31U + ((uint32_t)255U);
    return acc ^ (uint32_t)((((uint32_t)r ^ (uint32_t)z) & ((uint32_t)100U)));
}

int main(void)
{
    uint32_t k;
    for (k = 0U; k < 3U; k++) {
        pr(f0(k * 2U + 21U));
        pr(f1(k * 8U + 73U));
        pr(f2(k * 1U + 156U, k * 7U + 158U));
        pr(f3(k * 1U + 102U));
        pr(f4(k * 7U + 15U, k * 8U + 24U));
        pr(f5(k * 4U + 157U, k * 2U + 88U));
        pr(f6());
        pr(kr1((uint8_t)k, (int16_t)(k * 300), (uint32_t)5U));
        pr(va1(3U, k, k + 1U, k * 7U));
        pr(rc1(k + 2U) + rc2(k + 1U, 3));
    }
    pr((uint32_t)d);
    pr((uint32_t)q);
    pr((uint32_t)t);
    pr((uint32_t)j);
    pr((uint32_t)c);
    pr((uint32_t)r);
    pr((uint32_t)z);
    pr((uint32_t)b);
    pr(ga[0] + ga[1] + ga[2] + ga[3]);
    pr(gp.a + gp.b + gp.c);
    return 0;
}
