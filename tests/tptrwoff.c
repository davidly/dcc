/* BUG-097: scale 32-bit pointer offsets once for loads and stores. */
#include <stdint.h>
#include <stdio.h>

static int16_t words[16] = { 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120, 130, 140, 150, 160 };
static int32_t longs[16] = { 11, 21, 31, 41, 51, 61, 71, 81, 91, 101, 111, 121, 131, 141, 151, 161 };
static uint8_t bytes[16] = { 12, 22, 32, 42, 52, 62, 72, 82, 92, 102, 112, 122, 132, 142, 152, 162 };

static int16_t word_unsigned(int16_t *p, uint32_t n) { return *(p + (n & 3)); }
static int16_t word_signed(int16_t *p, int32_t n) { return *(p + (n & 3)); }
static int16_t word_constant(int16_t *p) { return *(p + (int32_t)2); }
static int16_t word_reversed(int16_t *p, uint32_t n) { return *((n & 3) + p); }
static int16_t word_subtract(int16_t *p, int32_t n) { return *(p - (n & 3)); }
static int16_t word_block_offset(int16_t *p, uint32_t n)
{
    { uint32_t offset = n; return *(p + (offset & 3)); }
}
static int16_t word_array(uint32_t n) { return *(words + (n & 3)); }
static int32_t long_unsigned(int32_t *p, uint32_t n) { return *(p + (n & 3)); }
static void word_store(int16_t *p, uint32_t n) { *(p + (n & 3)) = -1; }

/* controls */
static int16_t word_subscript(int16_t *p, uint32_t n) { return p[n & 3]; }
static int16_t word_short(int16_t *p, uint16_t n) { return *(p + (n & 3)); }
static uint8_t byte_unsigned(uint8_t *p, uint32_t n) { return *(p + (n & 3)); }

int main(void)
{
    printf("word unsigned %d\n", word_unsigned(words, 65538));
    printf("word signed %d\n", word_signed(words, 65538));
    printf("word constant %d\n", word_constant(words));
    printf("word reversed %d\n", word_reversed(words, 65538));
    printf("word subtract %d\n", word_subtract(words + 4, 65538));
    printf("word block offset %d\n", word_block_offset(words, 65538));
    printf("word array %d\n", word_array(65538));
    printf("long unsigned %d\n", (int16_t)long_unsigned(longs, 65538));
    word_store(words + 8, 65538);
    printf("word store %d %d\n", words[10], words[12]);
    printf("word subscript %d\n", word_subscript(words, 65538));
    printf("word short %d\n", word_short(words, 2));
    printf("byte unsigned %d\n", byte_unsigned(bytes, 65538));
    return 0;
}
