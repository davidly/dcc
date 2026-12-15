#include <stdint.h>

typedef uint8_t TA;
typedef int16_t TB;
struct P { uint8_t a; uint16_t b; uint32_t c; };
unsigned char r = (unsigned char)0u;
int32_t j = (int32_t)5u;
unsigned char x = (unsigned char)5u;
uint8_t c = (uint8_t)1u;
uint32_t p = (uint32_t)1u;
uint16_t n = (uint16_t)1u;
int16_t t = (int16_t)5u;
unsigned char a = (unsigned char)77u;
uint16_t ga[4] = { 1, 2, 3, 4 };



static uint32_t rc1(uint32_t n)
{
    uint8_t v = (uint8_t)(n * 3U);
    return r + v;
}

static uint32_t rc2(uint32_t n, uint8_t k)
{
    {
        int16_t t2 = (int16_t)(t * 100);
        return r + (uint32_t)t2 + (uint32_t)t;
    }
}


static uint32_t in1(uint32_t a) { return a * 3U + 1U; }
static uint32_t in2(uint32_t a, uint32_t b) { return (a ^ b) + (a & 7U); }
static uint32_t in4(uint32_t i) { return in1(i) + in2(i, 3U); }

static uint32_t f0(uint8_t k, int16_t i)
{
    uint32_t acc = 33U;
    int32_t b = (int32_t)((uint32_t)x);
    return acc ^ (((uint32_t)ga[((uint32_t)p) & 3] - ((uint32_t)9U)) >= ((int32_t)(uint32_t)c < (int32_t)(uint32_t)sizeof(b) ? ((uint32_t)5U) : (uint32_t)n) ? ((uint32_t)257U) : (((uint32_t)ga[((uint32_t)r) & 3] * (uint32_t)ga[((uint32_t)p) & 3]) + (in2((uint32_t)sizeof(n), (uint32_t)ga[((uint32_t)sizeof(c)) & 3]) + ((uint32_t)100U))));
}

static uint32_t f1(int16_t b, uint8_t p, unsigned char r)
{
    uint32_t acc = 35U;
    struct P k = { (uint8_t)((uint32_t)(in1(((uint32_t)17U)) < (uint32_t)j)), (uint16_t)(((uint32_t)a >> ((uint32_t)n & 7U))), (uint32_t)j };
    return acc ^ ((((uint32_t)ga[(((uint32_t)257U)) & 3] - (uint32_t)sizeof(j)) >> (((uint32_t)b * in4((uint32_t)sizeof(p))) & 7U)) + (((uint32_t)0U) << ((uint32_t)k.b & 7U)));
}

static uint32_t f2(int8_t c, TB b)
{
    uint32_t acc = 1U;
    for (TB k = 0; k < 3; k++) {
        if ((int32_t)((uint32_t)r != (uint32_t)ga[((uint32_t)b) & 3] && ((uint32_t)(sizeof(ga) / sizeof(ga[0]))) != 0U ? ((uint32_t)ga[(((uint32_t)2U)) & 3] << ((uint32_t)r & 7U)) : (uint32_t)ga[(in1((uint32_t)sizeof(t))) & 3]) < (int32_t)((uint32_t)sizeof(n) - ((uint32_t)sizeof(p) ^ (uint32_t)n))) goto I10;
        {
            int32_t z = (int32_t)(((uint32_t)sizeof(j) | (uint32_t)ga[(((uint32_t)9U)) & 3]));
            I10: z = (int32_t)(((uint32_t)5U));
            if (in4(((uint32_t)100U)) != ((uint32_t)z >> (((uint32_t)r != (uint32_t)p || ((uint32_t)r) != 0U ? (uint32_t)b : (uint32_t)a) & 7U)) && (((((uint32_t)1U) ^ (uint32_t)sizeof(b)) >> (((uint32_t)b | (uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 7U))) != 0U) {
                {
                    z = (int32_t)((uint32_t)((int32_t)((uint32_t)a < (uint32_t)ga[((uint32_t)t) & 3] ? (uint32_t)ga[((uint32_t)(sizeof(ga) / sizeof(ga[0]))) & 3] : (uint32_t)sizeof(p)) < (int32_t)((uint32_t)sizeof(p) - ((uint32_t)257U))));
                    c *= ((int32_t)(uint32_t)a < (int32_t)(uint32_t)sizeof(t) ? (in2((uint32_t)a, (uint32_t)ga[((uint32_t)ga[((uint32_t)ga[(((uint32_t)100U)) & 3]) & 3]) & 3]) ^ ((uint32_t)100U)) : (((uint32_t)x + ((uint32_t)1U)) + ((uint32_t)sizeof(k) & ((uint32_t)4095U))));
                    uint8_t q[4] = { (uint8_t)((uint32_t)1U) };
                }
            } else {
            }
        }
    }
    unsigned char x[4U + ((((uint32_t)x & ((uint32_t)2U))) & 3U)];
    static TB k = (int16_t)200U;
    return acc ^ (((uint32_t)0U) >> (((in1((uint32_t)k) != (uint32_t)a || (((uint32_t)255U)) != 0U ? ((uint32_t)2U) : (uint32_t)k) - (((uint32_t)3U) | (uint32_t)sizeof(b))) & 7U));
}

static uint32_t f3(uint32_t i)
{
    uint32_t acc = 7U;
    return acc ^ (uint32_t)sizeof(a);
}

static uint32_t f4(uint16_t b, int8_t k)
{
    uint32_t acc = 73U;
    return acc ^ (uint32_t)(((uint32_t)ga[((uint32_t)p) & 3] & (uint32_t)sizeof(r)) == (uint32_t)a);
}

static uint32_t f5(TA t)
{
    uint32_t acc = 54U;
    struct P x = { (uint8_t)(((uint32_t)sizeof(t) - (uint32_t)sizeof(t))), (uint16_t)(((uint32_t)r == (uint32_t)j ? (uint32_t)sizeof(j) : f3((uint32_t)a))), (uint32_t)((uint32_t)n != (uint32_t)p && (((uint32_t)1000U)) != 0U) };
    return acc ^ ((uint32_t)r | (uint32_t)x.b);
}

static uint32_t f6(TA i)
{
    uint32_t acc = 42U;
    struct P b = { (uint8_t)((uint32_t)sizeof(t)), (uint16_t)(((uint32_t)n * (uint32_t)sizeof(i))), ((uint32_t)sizeof(i) + (uint32_t)ga[((uint32_t)p) & 3]) };
    return acc ^ ((((uint32_t)sizeof(a) >> (((uint32_t)15U) & 7U)) << (((uint32_t)r | (uint32_t)x) & 7U)) << ((((uint32_t)b.a & (uint32_t)n) << ((in4((uint32_t)b.c) * ((uint32_t)3U)) & 7U)) & 7U));
}

static uint32_t f7(void)
{
    uint32_t acc = 53U;
    uint16_t z[2] = { (uint16_t)((uint32_t)17U) };
    return acc ^ ((uint32_t)((uint32_t)(sizeof(z) / sizeof(z[0])) == (uint32_t)ga[((uint32_t)a) & 3]) - (((uint32_t)z[(((uint32_t)257U)) & 1] & (uint32_t)r) * ((uint32_t)sizeof(p) << ((uint32_t)j & 7U))));
}

static uint32_t f8(uint8_t q)
{
    uint32_t acc = 15U;
    return acc ^ in2(((uint32_t)sizeof(p) << ((uint32_t)n & 7U)), ((uint32_t)ga[((uint32_t)t) & 3] | ((uint32_t)2U)));
}

int main(void)
{
}
