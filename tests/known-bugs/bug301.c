/* BUG-301: rows of structs in an array whose length the initializer gives. */
#include <stdint.h>
#include <stdio.h>

struct T { int8_t a, b; };
struct T g[][2] = { { 1, 2 }, { 3, 4 }, { 5, 6 }, { 7, 8 } };

int main(void)
{
    static struct T s[][2] = { { 1, 2 }, { 3, 4 }, { 5, 6 }, { 7, 8 } };
    printf("%d %d\n", (int)(sizeof g / sizeof g[0]), g[1][0].a);
    printf("%d %d\n", (int)(sizeof s / sizeof s[0]), s[1][0].a);
    return 0;
}
