/* BUG-102: a chained designator at the top level of a local struct array
 * initializer, such as `[1].b = 8`, is rejected with "expected '='". */
#include <stdio.h>
#include <stdint.h>

struct P {
    int32_t a;
    int32_t b;
};

int main(void)
{
    struct P v[3] = { [1].b = 8, [2].a = 5 };

    printf("%d %d\n", (int)v[0].a, (int)v[0].b);
    printf("%d %d\n", (int)v[1].a, (int)v[1].b);
    printf("%d %d\n", (int)v[2].a, (int)v[2].b);
    return 0;
}
