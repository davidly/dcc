/* BUG-109: a two-dimensional array of structs with a nested brace initializer
 * is rejected: a local one with DCC-E1003 "malformed initializer expression",
 * a file-scope one with DCC-E1103 "expected '}'". A one-dimensional array of
 * structs works. */
#include <stdio.h>
#include <stdint.h>

struct P {
    int32_t a;
    int32_t b;
};

int main(void)
{
    struct P w[2][2] = { {{1, 2}, {3, 4}}, {{5, 6}, {7, 8}} };

    printf("%d %d\n", (int)w[0][1].a, (int)w[1][0].b);
    return 0;
}
