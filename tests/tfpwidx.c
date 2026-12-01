/* BUG-096: use 32-bit subscripts to call and copy function pointers. */
#include <stdint.h>
#include <stdio.h>

static int16_t up(int16_t x) { return x + 1; }
static int16_t down(int16_t x) { return x - 1; }
static int16_t (*table[2])(int16_t) = { up, down };
static int16_t data[2] = { 10, 20 };

static int16_t unsigned_long_index(int16_t n, uint32_t w) { return table[w & 1](n); }
static int16_t long_index(int16_t n, int32_t w) { return table[w & 1](n); }
static int16_t copied(int16_t n, uint32_t w)
{
    int16_t (*f)(int16_t) = table[w & 1];

    return f(n);
}

/* controls */
static int16_t word_index(int16_t n, uint32_t w) { return table[(uint16_t)(w & 1)](n); }
static int16_t starred(int16_t n, uint32_t w) { return (*table[w & 1])(n); }
static int16_t data_index(uint32_t w) { return data[w & 1]; }

int main(void)
{
    printf("unsigned long index %d %d\n", unsigned_long_index(5, 0), unsigned_long_index(5, 65537));
    printf("long index %d %d\n", long_index(5, 0), long_index(5, 65537));
    printf("copied %d %d\n", copied(5, 0), copied(5, 65537));
    printf("word index %d %d\n", word_index(5, 0), word_index(5, 65537));
    printf("starred %d %d\n", starred(5, 0), starred(5, 65537));
    printf("long constant %d\n", table[1L](5));
    printf("data index %d %d\n", data_index(0), data_index(65537));
    return 0;
}
