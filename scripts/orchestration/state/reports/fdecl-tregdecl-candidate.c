/* BUG-110: every declarator of a `register` declaration is a narrowing candidate. */
#include <stdint.h>
#include <stdio.h>

static int32_t grid[6][5];
static int32_t total;
static int16_t fib[300];

static int32_t two_counters(void)
{
    register int i, j;
    int32_t sum = 0;

    for (i = 0; i < 6; i++)
        for (j = 0; j < 5; j++) {
            grid[i][j] = (int32_t)(i * 10 + j);
            sum += grid[i][j];
        }
    return sum;
}

static int32_t three_counters(void)
{
    register int a, b, c;
    int32_t sum = 0;

    for (a = 0; a < 3; a++)
        for (b = 0; b < 4; b++)
            for (c = 0; c < 5; c++)
                sum += (int32_t)(a * 100 + b * 10 + c);
    return sum;
}

static int32_t mixed(int16_t n)
{
    register int i, k;
    int m, j;
    int32_t sum = 0;

    for (i = 0; i < 4; i++)
        for (m = 0; m < 3; m++)
            sum += (int32_t)(i + m);
    for (j = 0; j < n; j++)
        for (k = 0; k < 7; k++)
            sum += (int32_t)(j ^ k);
    return sum;
}

static int32_t nested_blocks(void)
{
    int32_t sum = 0;

    {
        register int p, q;

        for (p = 0; p < 5; p++)
            for (q = 0; q < 5; q++)
                sum += (int32_t)(p * q);
        {
            register int r, s;

            for (r = 1; r < 4; r++)
                for (s = 1; s < 4; s++)
                    sum += r * 7 + s;
        }
        for (q = 0; q < 3; q++)
            sum += q;
    }
    return sum;
}

static int32_t after_array_probe(void)
{
    register int u, v;
    int32_t sum = 0;
    uint8_t bytes[8];

    for (u = 0; u < 8; u++)
        bytes[u] = (uint8_t)(u * 3);
    for (v = 0; v < 8; v++)
        sum += bytes[v];
    return sum;
}

static int32_t wide_second(void)
{
    register int x, y;
    int32_t sum = 0;

    for (x = 0; x < 3; x++)
        for (y = 0; y < 280; y++)
            sum += y & x;
    return sum;
}

static int32_t index_second(void)
{
    register int lo, hi;
    int32_t sum = 0;

    for (lo = 0; lo < 4; lo++)
        for (hi = 250; hi < 300; hi += 7)
            sum += fib[hi] + lo;
    return sum;
}

static int32_t grown_second(void)
{
    register int a, b;
    int32_t sum = 0;

    for (a = 0; a < 5; a++) {
        b = a;
        b *= 100;
        b += 70;
        sum += b;
    }
    return sum;
}

static int32_t address_third(void)
{
    register int a, b;
    int c;
    int *pc = &c;
    int32_t sum = 0;

    for (a = 0; a < 5; a++)
        for (b = 0; b < 4; b++) {
            *pc = a + b;
            sum += c;
        }
    return sum;
}

static int32_t negative_second(void)
{
    register int c, d;
    int32_t sum = 0;

    for (c = 0; c < 4; c++)
        for (d = 3; d >= 0; d--)
            sum += c * d;
    return sum;
}

static int32_t funcptr_then_register(int32_t (*f)(int32_t), int32_t n)
{
    register int i, j;
    int32_t sum = 0;

    for (i = 0; i < n; i++)
        for (j = 0; j < 3; j++)
            sum += f(i + j);
    return sum;
}

static int32_t twice(int32_t v) { return v * 2; }

static int32_t file_scope_probe(void)
{
    register int i, j;

    for (i = 0; i < 6; i++)
        for (j = 0; j < 5; j++)
            total += grid[i][j] & 3;
    return total;
}

int main(void)
{
    int i;

    for (i = 0; i < 300; i++)
        fib[i] = (int16_t)(i * 5 - 20);
    printf("two %ld\n", (long)two_counters());
    printf("three %ld\n", (long)three_counters());
    printf("mixed %ld\n", (long)mixed(5));
    printf("blocks %ld\n", (long)nested_blocks());
    printf("array %ld\n", (long)after_array_probe());
    printf("wide %ld\n", (long)wide_second());
    printf("index %ld\n", (long)index_second());
    printf("grown %ld\n", (long)grown_second());
    printf("address %ld\n", (long)address_third());
    printf("negative %ld\n", (long)negative_second());
    printf("funcptr %ld\n", (long)funcptr_then_register(twice, 4));
    printf("file %ld\n", (long)file_scope_probe());
    return 0;
}
