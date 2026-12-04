/* Regression for Clang-oracle integer seed 2016072. */
/* The inner integer update uses integer subtraction while hiding callback. */
#include <stdio.h>
#include <stdint.h>

static uint8_t func(void) { return 4; }
static uint8_t (*callback)(void) = func;
static unsigned char result;

static void test(void)
{
    {
        unsigned short callback = 1;
        result = --callback - (uint32_t)1;
    }
}

int main(void)
{
    test();
    printf("%u %u\n", (unsigned)result, (unsigned)callback());
    return 0;
}
