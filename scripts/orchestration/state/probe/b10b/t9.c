#include <stdio.h>
#include <stdint.h>
struct T { int16_t k; int16_t m[2][2]; };
int main(void)
{
    struct T t = { .m[1][0] = 3 };
    int16_t a[2][2] = { [1][0] = 3 };
    printf("%d %d\n", (int)t.m[1][0], (int)a[1][0]);
    return 0;
}
