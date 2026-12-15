#include <stdio.h>
#include <stdint.h>
static int16_t inc(int16_t x) { return x + 1; }
static int16_t (*pick(int16_t k))(int16_t) { (void)k; return inc; }
int main(void)
{
    int16_t a = 5;
    int16_t (*pick(int16_t))(int16_t);
    printf("%d\n", (int)pick(0)(a));
    return 0;
}
