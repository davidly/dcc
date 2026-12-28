/* A signed byte shifted right in place by an unsigned count read through a comma
 * expression is shifted arithmetically (BUG-213). */
#include <stdint.h>
#include <stdio.h>

int16_t f(int8_t a, uint16_t b)
{
    int8_t v = a;

    {
        uint16_t y = b;

        v >>= (y, y);
        return v;
    }
}

int main(void)
{
    static const int8_t A[] = { -128, -64, -2, -1, 0, 1, 63, 127 };
    int i;
    int c;

    for (i = 0; i < 8; i++)
        for (c = 0; c < 16; c++)
            printf("%d %d %d\n", A[i], c, (int)f(A[i], (uint16_t)c));
    return 0;
}
