/* BUG-150: a nested block after `T a, b;` (T an array typedef) must not turn b into a scalar. */
#include <stdint.h>
#include <stdio.h>

typedef int16_t row[4];
typedef uint8_t bytes[8];
typedef int16_t (*unary)(int16_t);

static row file_a, file_b;

static int16_t twice(int16_t v) { return (int16_t)(v * 2); }
static int16_t negate(int16_t v) { return (int16_t)-v; }

static long two_rows(void)
{
    row a, b;

    { int16_t z; z = 1; (void)z; }
    a[1] = 2;
    b[2] = 3;
    b[3] = 5;
    return (long)sizeof(a) * 100 + (long)sizeof(b) * 10 + a[1] + b[2] + b[3];
}

static long three_rows(void)
{
    row a, b, c;

    a[0] = 1;
    { int16_t z; z = 2; a[1] = z; }
    b[3] = 4;
    { int16_t y = 3; c[2] = y; }
    return (long)sizeof(c) * 10 + a[0] + a[1] + b[3] + c[2];
}

static long byte_rows(void)
{
    bytes v, w;
    int16_t i;
    long sum = 0;

    { int16_t z; z = 1; (void)z; }
    for (i = 0; i < 8; i++) {
        v[i] = (uint8_t)(i * 3);
        w[i] = (uint8_t)(v[i] + 1);
    }
    for (i = 0; i < 8; i++)
        sum += w[i];
    return (long)sizeof(w) * 1000 + sum;
}

static long pointers(void)
{
    unary f, g;

    { int16_t z; z = 1; (void)z; }
    f = twice;
    g = negate;
    return f(7) + g(5);
}

static long nested_levels(void)
{
    row a, b;

    {
        row c, d;

        { int16_t z; z = 6; d[3] = z; }
        c[0] = 1;
        b[1] = (int16_t)(c[0] + d[3]);
    }
    a[3] = 9;
    return (long)sizeof(b) * 10 + a[3] + b[1];
}

static long file_scope(void)
{
    file_a[3] = 1;
    file_b[3] = 2;
    return (long)sizeof(file_b) * 10 + file_a[3] + file_b[3];
}

int main(void)
{
    printf("rows %ld\n", two_rows());
    printf("three %ld\n", three_rows());
    printf("bytes %ld\n", byte_rows());
    printf("pointers %ld\n", pointers());
    printf("levels %ld\n", nested_levels());
    printf("file %ld\n", file_scope());
    return 0;
}
