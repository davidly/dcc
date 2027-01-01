/* An inlined function converts its argument to the type of the parameter
 * (BUG-414, BUG-298), and every `return` to the type of the function (BUG-372). */
#include <stdio.h>
#include <stdint.h>

static inline int narrow(unsigned char c) { return c > 100; }
static inline int through(unsigned char c) { unsigned char *z = &c; return *z > 100; }
static inline int truth(_Bool b) { _Bool *z = &b; return *z + 1; }
static inline long minus(signed char c) { signed char *z = &c; return -(long)*z; }
static inline int size(unsigned char c) { return sizeof c; }
static inline int half(uint16_t n) { return n >> 1 > 20000; }
static inline int below(uint16_t n) { return n / 2 > 0; }

static inline uint16_t word(uint16_t n) { uint16_t *z = &n; if (*z > 3) return *z; return 1; }
static inline uint8_t low(int n) { if (n) return n; return 5; }
static inline int32_t wide(int32_t n) { if (n == 3) return 0; return n; }
static inline float real(int n) { if (n == 3) return 1.5f; else if (n == 4) return 7; return n; }
static inline int16_t limit(int32_t n)
{
    if (n > 32767) return 32767;
    if (n < -32768) return -32768;
    return (int16_t)n;
}

int main(void)
{
    int16_t i = 300, m = -2;
    int32_t big = 70000;

    printf("%d %d %d %d\n", narrow(i), through(i), narrow(300), truth(i));
    printf("%ld %d %d %d %d\n", minus(i), size(i), size(1), half(m), below(-3));
    printf("%ld %ld %d\n", (long)word(40000u), (long)word(m), low(i));
    printf("%ld %ld %d\n", (long)wide(big), (long)wide(3), (int)(real(3) * 2 + real(4) + real(9)));
    printf("%d %d %d\n", limit(big), limit(-big), limit(big - 69999));
    return 0;
}
