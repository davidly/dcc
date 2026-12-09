/* BUG-211: a small `static inline` callee that reads a file-scope object
 * whose name a local of the caller also uses is inlined with the caller's
 * local: the clone's identifier is re-resolved by name in the caller's scope.
 * `addg` and `shad` must read the global `a` (5), not the caller's local
 * `a` (10). */
#include <stdint.h>
#include <stdio.h>

int16_t a;

static inline int16_t addg(int16_t x)
{
    return x + a;
}

static inline int16_t shad(int16_t x)
{
    int16_t a2 = x * 2;

    return a2 + a;
}

int16_t f(int16_t n)
{
    int16_t a = 10;
    int16_t r = 0;

    {
        int16_t x = 3;

        r += addg(x) + shad(a);
    }
    return r + n;
}

int main(void)
{
    a = 5;
    printf("%d\n", (int)f(1));
    return 0;
}
