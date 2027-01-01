/* The result of an inlined if/return body in a byte (BUG-417), a size_t sum after a comma (BUG-418) and a local that
 * takes over the slot of another call's argument (BUG-419). */
#include <stdio.h>
#include <stdint.h>

static uint32_t big = 5;
static uint16_t word = 50000u;
static int8_t six = -6;
static int32_t seen;

static inline int8_t byte(int8_t a) { int8_t *q = &a; if (*q < 2) return 0; return *q; }
static inline int16_t pick(int16_t a) { if (a < -12) return a == 3; else return a; }
static inline _Bool nested(int16_t a) { return pick(a); }
static inline _Bool either(int16_t a) { return a ? a : 0; }

static inline uint16_t local(int16_t a) { uint16_t t = 60000u; return 1 + (big ? (uint32_t)t : 9UL) + a; }
static inline int32_t narrow(int16_t a, const int8_t b) { if (b > 2) return 4; return b + a; }

static int32_t sum(void) { return (seen = 1, sizeof(int16_t) + six); }

int main(void)
{
    _Bool b = byte(7);
    _Bool c = pick(300);
    int8_t s = pick(300);
    uint8_t u = pick(-5);
    int32_t x;

    printf("%d %d %d %d\n", b, c, s, u);
    printf("%d %d %d\n", nested(7), nested(0), either(256));
    x = sum();
    printf("%d\n", (x & 0xffff) == 65532u);
    printf("%d\n", x == (int32_t)(size_t)-4);
    if (narrow(1, word))
        printf("yes\n");
    x = local(2);
    printf("%ld\n", (long)x);
    return 0;
}
