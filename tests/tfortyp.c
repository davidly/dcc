/* A for-init or block variable that hides an outer name of another type is
 * typed by its own declaration: arithmetic, subscripts, sizeof, comparisons. */
#include <stdio.h>
#include <stdint.h>

struct A { int8_t c; int32_t l; };

static int8_t ga[8] = { 5, 6, 7, 8, 9, 10, 11, 12 };
static uint8_t gb[3] = { 200, 100, 50 };

static int32_t za[2] = { 1, 2 };
static float zf = 3;
static int32_t zl = 5;
static int8_t zc = 7;
static int16_t zi = 7;
static int zj = 2;

static void out(const char *what, int32_t v) { printf("%s %ld\n", what, (long)v); }

static void constant_hides_array(void)
{
    int32_t s = 0;
    int n = 0;

    for (const int16_t za = 2; n < 4; n++) {
        s += za * 3;
        s += ga[za];
    }
    out("const", s);
}

static void volatile_hides_float(void)
{
    int32_t s = 0;
    int n = 0;

    for (volatile int16_t zf = 2; n < 4; zf++, n++) {
        s += zf * 3;
        s += ga[zf];
    }
    out("volatile", s + (int32_t)zf);
}

static void float_hides_long(void)
{
    int32_t s = 0;

    for (float zl = 0.5f; zl < 4; zl += 1)
        s += (int32_t)(zl * 2);
    out("float", s + zl);
}

static void struct_hides_long(void)
{
    int32_t s = 0;

    for (struct A zl = { 0, 70000L }; zl.c < 4; zl.c++)
        s += zl.l + zl.c;
    out("struct", s + zl);
}

static void pointer_hides_long(void)
{
    int32_t s = 0;

    for (int8_t *zl = ga; zl < ga + 4; zl++) {
        s += *zl;
        s += zl[1];
        s += zl - ga;
    }
    out("pointer", s + zl);
}

static void array_hides_long(void)
{
    int32_t s = 0;

    for (int16_t zl[2] = { 0, 7 }; zl[0] < 4; zl[0]++)
        s += zl[1] + zl[0];
    out("array", s + zl);
}

static void long_hides_byte(void)
{
    for (int32_t zc = -70000L; zc < 1; zc = 5)
        out("long", zc / 3);
    out("outer", zc);
}

static void size_of_long(void)
{
    for (int32_t zi = -70000L; zi < 1; zi = 5)
        out("sizeof", (int16_t)sizeof zi);
    { struct A zi[3]; out("sizeof", (int16_t)(sizeof zi / sizeof zi[0])); }
    out("sizeof", (int16_t)sizeof zi);
}

/* A byte is widened by its own signedness, not by the hidden object's. */
static void byte_hides_word(void)
{
    int16_t r = 0;
    int32_t w = 7;
    uint16_t u = 0;

    for (uint8_t zj = gb[0]; zj > 195; zj--)
        r += zj;
    out("byte", r);
    for (int8_t zl = -3; zl < 2; zl++) {
        r -= zl;
        r ^= zl;
        r = r + zl * 2;
    }
    out("byte", r);
    for (uint8_t zl = gb[1]; zl < 104; ++zl) {
        w += zl << 2;
        w *= zl;
        w %= 9973;
    }
    out("byte", w);
    for (unsigned char zj = gb[2]; zj < 53; zj++) {
        u += zj;
        u |= zj;
        u <<= (zj & 1);
    }
    out("byte", u);
}

/* Integers before a pointer or an array that hides an integer. */
static void subscript_reversed(void)
{
    enum { ONE = 1 };
    int32_t s = 0;

    {
        int8_t *zi = ga;
        int16_t zj[3] = { 10, 20, 30 };

        ONE[zi] = 40;
        s += ONE[zi] + 2[zi];
        2[zj] = 5;
        s += ONE[zj] + zj[ONE + 1];
        ga[1] = 6;
    }
    out("subscript", s);
}

int main(void)
{
    constant_hides_array();
    volatile_hides_float();
    float_hides_long();
    struct_hides_long();
    pointer_hides_long();
    array_hides_long();
    long_hides_byte();
    size_of_long();
    byte_hides_word();
    subscript_reversed();
    out("outer", za[1] + zl + zi + zj);
    return 0;
}
