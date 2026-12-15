#include <stdio.h>
#include <stdint.h>

static int16_t inc(int16_t x) { return x + 1; }
static int16_t (*pick(int16_t k))(int16_t) { return inc; }

int main(void)
{
    int16_t a = 5;
    int16_t b = 7;
    int16_t (*pick(int16_t))(int16_t);
    int16_t r = pick(0)(a);
    printf("%d %d %d\n", (int)a, (int)b, (int)r);
    return 0;
}
