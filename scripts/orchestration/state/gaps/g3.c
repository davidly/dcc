#include <stdio.h>
#include <stdint.h>

struct P { int32_t a; int32_t b; };

int main(void)
{
    struct P v[3] = { [1].b = 8, [2].a = 5 };
    printf("%d %d %d %d %d %d\n", (int)v[0].a, (int)v[0].b, (int)v[1].a, (int)v[1].b, (int)v[2].a, (int)v[2].b);
    return 0;
}
