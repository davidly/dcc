#include <stdio.h>
#include <stdint.h>
struct T { int16_t k; int16_t m[2][2]; };
int main(void)
{
    struct T t[2] = { [1].m[1][0] = 3, [0].m[0][1] = 4 };
    static struct T s[2] = { [1].m[1][0] = 3, [0].m[0][1] = 4 };
    printf("%d %d %d %d %d %d\n", (int)t[1].m[1][0], (int)t[0].m[0][1], (int)t[0].m[1][1], (int)s[1].m[1][0], (int)s[0].m[0][1], (int)s[1].k);
    return 0;
}
