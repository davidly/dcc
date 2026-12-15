#include <stdio.h>
#include <stdint.h>
struct T { int16_t k; int16_t m[2][2]; };
int main(void)
{
    struct T t = { .m[1][0] = 3 };
    printf("%d %d\n", (int)t.m[1][0], (int)t.k);
    return 0;
}
