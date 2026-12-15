#include <stdio.h>
#include <stdint.h>
struct T { int16_t k; int16_t m[2][2]; int16_t n[4]; };
static void junk(void) { volatile int16_t j[64]; int i; for (i = 0; i < 64; ++i) j[i] = 0x55; }
static int use(void)
{
    struct T t = { .m = { [1] = {3} }, .n = { [2] = 5 } };
    return t.m[0][0] + t.m[0][1] + t.n[0] + t.n[1] + t.k;
}
int main(void)
{
    junk();
    printf("%d\n", use());
    return 0;
}
