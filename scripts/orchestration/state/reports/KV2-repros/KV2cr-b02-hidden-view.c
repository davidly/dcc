#include <stdio.h>
#include <stdint.h>
#include <stdarg.h>

typedef uint8_t TA;
typedef int16_t TB;
struct P { uint8_t a; uint16_t b; uint32_t c; };
uint8_t y = (uint8_t)200u;
int16_t k = (int16_t)77u;
int8_t x = (int8_t)77u;
char p = (char)1u;
uint32_t q = (uint32_t)200u;
uint16_t i = (uint16_t)5u;
int8_t d = (int8_t)5u;
uint16_t ga[4] = { 1, 2, 3, 4 };
struct P gp = { 1, 2, 3 };

static void pr(uint32_t v) { printf("%lu\n", (unsigned long)v); }


static uint32_t kr1(a, b, c)
    uint8_t a;
    int16_t b;
    uint32_t c;
{
    uint32_t r = c;
    {
        r += b;
    }
    r += (uint32_t)b;
    return r;
}


static uint32_t va1(uint32_t n, ...)
{
    va_list ap;
    uint32_t s = 0U;
    va_start(ap, n);
    for (i = 0U; i < n; i++) {
        uint32_t v = va_arg(ap, uint32_t);
        {
            uint8_t i = (uint8_t)v;
            s += i;
        }
        s = s * 3U + v;
    }
    return s;
}

static uint32_t f0(void)
{
    uint32_t acc = 84U;
    return acc ^ (uint32_t)((uint32_t)ga[((uint32_t)p) & 3] > ((uint32_t)4095U));
}

static uint32_t f2(int32_t q)
{
    uint32_t acc = 11U;
    q = (int32_t)((((uint32_t)(sizeof(ga) / sizeof(ga[0])) << (((uint32_t)17U) & 7U)) | ((uint32_t)ga[((uint32_t)sizeof(q)) & 3] >> ((uint32_t)sizeof(d) & 7U))) > (((uint32_t)p - ((uint32_t)17U)) & ((uint32_t)5U)) ? (uint32_t)x : (uint32_t)sizeof(x));
    int32_t *x = &q;
    return acc ^ ((((uint32_t)d >> ((uint32_t)*x & 7U)) << ((uint32_t)*x & 7U)) ^ ((uint32_t)((uint32_t)*x > kr1((uint8_t)((uint32_t)i), (int16_t)((uint32_t)ga[((uint32_t)q) & 3]), (uint32_t)((uint32_t)p))) >> (((uint32_t)sizeof(p) + ((uint32_t)7U)) & 7U)));
}

static uint32_t f4(int8_t p, TB k)
{
    uint32_t acc = 64U;
    int16_t q[8] = { (int16_t)((uint32_t)1U), (int16_t)((uint32_t)1000U), (int16_t)((uint32_t)2U), (int16_t)((uint32_t)5U), (int16_t)((uint32_t)9U), (int16_t)((uint32_t)9U), (int16_t)((uint32_t)31U), (int16_t)((uint32_t)257U) };
    k = (int16_t)((uint32_t)d);
    return acc ^ ((uint32_t)0U);
}

static uint32_t f7(char r)
{
    uint32_t acc = 72U;
    acc = acc * 31U + ((uint32_t)sizeof(k) & (((uint32_t)p * (uint32_t)sizeof(q)) * ((uint32_t)0U)));
    return acc ^ (((uint32_t)257U) * ((uint32_t)p + (uint32_t)i));
}

int main(void)
{
    uint32_t k;
    for (k = 0U; k < 3U; k++) {
        pr(f0());
        pr(f2(k * 3U + 109U));
        pr(f4(k * 9U + 80U, k * 5U + 29U));
        pr(f7(k * 2U + 121U));
        pr(va1(3U, k, k + 1U, k * 7U));
    }
    pr((uint32_t)k);
    pr((uint32_t)p);
    pr((uint32_t)i);
    pr(ga[0] + ga[1] + ga[2] + ga[3]);
    pr(gp.a + gp.b + gp.c);
}
