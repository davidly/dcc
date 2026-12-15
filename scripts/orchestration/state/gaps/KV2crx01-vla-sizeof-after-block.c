#include <stdio.h>
#include <stdint.h>

typedef uint8_t TA;
struct P { uint8_t a; uint16_t b; uint32_t c; };
uint32_t r = (uint32_t)0u;
int8_t i = (int8_t)5u;
int16_t k = (int16_t)1234u;
unsigned char a = (unsigned char)77u;
int16_t j = (int16_t)1u;
char c = (char)0u;
unsigned char b = (unsigned char)5u;
uint8_t n = (uint8_t)1u;
uint16_t ga[4] = { 1, 2, 3, 4 };

static void pr(uint32_t v) { printf("%lu\n", (unsigned long)v); }


static uint32_t kr1(a, b, c)
    uint8_t a;
    int16_t b;
    uint32_t c;
{
    return r;
}


static uint32_t va1(uint32_t n, ...)
{
    uint32_t s = 0U;
    return s;
}


static uint32_t rc1(uint32_t n)
{
    uint8_t v = (uint8_t)(n * 3U);
    return r + v;
}

static uint32_t rc2(uint32_t n, uint8_t k)
{
    int8_t t = (int8_t)(n + k);
        return (uint32_t)t;
}



static uint32_t f0(void)
{
    uint32_t acc = 34U;
    struct P x = { (uint8_t)(((uint32_t)sizeof(r) << (((uint32_t)9U) & 7U))), (uint16_t)(((uint32_t)k & (uint32_t)sizeof(j))), ((uint32_t)sizeof(a) << ((uint32_t)sizeof(i) & 7U)) };
    return acc ^ (((uint32_t)r & ((uint32_t)15U)) ? (uint32_t)b : (((uint32_t)x.c | (uint32_t)j) - kr1((uint8_t)((uint32_t)n), (int16_t)(((uint32_t)15U)), (uint32_t)((uint32_t)sizeof(n)))));
}

static uint32_t f1(unsigned char b)
{
    uint32_t acc = 92U;
    return acc ^ (uint32_t)(sizeof(ga) / sizeof(ga[0]));
}

static uint32_t f2(TA c, int16_t i)
{
    uint32_t acc = 48U;
    return acc ^ ((uint32_t)sizeof(n) - ((uint32_t)k << ((uint32_t)(((uint32_t)b & ((uint32_t)255U))) & 7U)));
}

static uint32_t f3(TA t)
{
    uint32_t acc = 7U;
    {
        acc = acc * 31U + (((uint32_t)c << ((uint32_t)k & 7U)) != ((uint32_t)31U) && (((uint32_t)b | (uint32_t)sizeof(a))) != 0U ? (uint32_t)sizeof(a) : (((int32_t)(uint32_t)sizeof(t) < (int32_t)(uint32_t)k ? ((uint32_t)9U) : ((uint32_t)100U)) - ((uint32_t)sizeof(k) ^ (uint32_t)sizeof(r))));
    }
    int8_t a[4U + (((uint32_t)(((uint32_t)4095U) >= (uint32_t)ga[(((uint32_t)1U)) & 3])) & 3U)];
    return acc ^ ((uint32_t)t << (((uint32_t)sizeof(i) ^ ((uint32_t)c - (uint32_t)(sizeof(a) / sizeof(a[0])))) & 7U));
}

int main(void)
{
    for (k = 0U; k < 3U; k++) {
        pr(f3(k * 1U + 98U));
    }
}
