/* An inline function that calls a parameter: with a function's name the call
 * is direct; any other pointer is passed to a real call (BUG-276). */
#include <stdint.h>
#include <stdio.h>

static int16_t next(int16_t a) { return (int16_t)(a + 1); }
static int16_t twice(int16_t a) { return (int16_t)(a * 2); }
static int32_t wide(int16_t a) { return a * 100000L; }
static uint8_t low(uint16_t a) { return (uint8_t)a; }

static inline int16_t apply(int16_t (*k)(int16_t), int16_t n) { return (int16_t)(k(n) + 1); }
static inline int16_t both(int16_t (*k)(int16_t), int16_t (*l)(int16_t), int16_t n)
{
    return (int16_t)(k(l(n)) - l((*k)(n)));
}
static inline int32_t big(int32_t (*k)(int16_t), int16_t n) { return k(n) + 7; }
static inline uint8_t cut(uint8_t (*k)(uint16_t), uint16_t n) { return k(n); }
static inline void run(int16_t (*k)(int16_t), int16_t *out) { *out = k(*out); }

static int16_t (*gp)(int16_t) = twice;
static int16_t (*tab[2])(int16_t) = { next, twice };

static int16_t (*pick(int16_t i))(int16_t) { return tab[i & 1]; }

int main(void)
{
    int16_t i, v = 5;
    int16_t (*lp)(int16_t) = next;

    printf("%d %d %d\n", apply(next, 2), apply(&twice, 9), apply(lp, 4));
    printf("%d %d\n", apply(gp, 21), both(next, twice, 10));
    printf("%d %d\n", both(gp, lp, 3), both(lp, gp, 3));
    printf("%ld\n", (long)big(wide, 3));
    printf("%u\n", cut(low, 0x1ff));
    run(next, &v);
    run(gp, &v);
    printf("%d\n", v);
    for (i = 0; i < 2; ++i)
        printf("%d %d\n", apply(tab[i], 30), apply(pick(i), i));
    {
        int16_t (*lp)(int16_t) = twice;
        printf("%d %d\n", apply(lp, 8), apply(i > 1 ? next : lp, 8));
    }
    return 0;
}
