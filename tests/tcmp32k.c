/* Signed 32-bit comparisons with constants that end in a branch, at the
 * bounds of each half and of the type, plain and negated. */
#include <stdio.h>
#include <stdint.h>

#define ROW(NAME, K) \
    static unsigned NAME(int32_t v) \
    { \
        unsigned r = 0; \
        if (v < (K)) r |= 1; \
        if (v <= (K)) r |= 2; \
        if (v > (K)) r |= 4; \
        if (v >= (K)) r |= 8; \
        if (!(v < (K))) r |= 16; \
        if (!(v > (K))) r |= 32; \
        if ((K) < v) r |= 64; \
        if ((K) >= v) r |= 128; \
        return r; \
    }

ROW(zero, 0L)
ROW(one, 1L)
ROW(minus_one, -1L)
ROW(low_half, 65535L)
ROW(high_half, 65536L)
ROW(negative, -65536L)
ROW(mixed, -70000L)
ROW(largest, 2147483647L)
ROW(below_largest, 2147483646L)
ROW(smallest, (-2147483647L - 1))

static const int32_t values[] = {
    -2147483647L - 1, -2147483647L, -70001L, -70000L, -69999L, -65537L,
    -65536L, -65535L, -1L, 0L, 1L, 2L, 65534L, 65535L, 65536L, 65537L,
    2147483645L, 2147483646L, 2147483647L
};

/* The branch carries values into the loop and out of it. */
static int32_t loop(int32_t from, int16_t step)
{
    int32_t sum = 0, last = from;
    int16_t n = 0;

    for (int32_t v = from; v < 70000L; v += step) {
        if (v >= 69000L && n > 3)
            break;
        last = v;
        sum += v;
        n++;
    }
    return sum + last + n;
}

int main(void)
{
    unsigned i;

    for (i = 0; i < sizeof values / sizeof values[0]; i++) {
        int32_t v = values[i];

        printf("%ld %u %u %u %u %u %u %u %u %u %u\n", (long)v, zero(v), one(v),
               minus_one(v), low_half(v), high_half(v), negative(v), mixed(v),
               largest(v), below_largest(v), smallest(v));
    }
    printf("%ld\n", (long)loop(-70000L, 20000));
    printf("%ld\n", (long)loop(60000L, 3000));
    printf("%ld\n", (long)loop(70000L, 1));
    return 0;
}
