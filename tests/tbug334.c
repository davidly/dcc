/* BUG-334: the bound of a block array measures the array that it hides. */
#include <stdint.h>
#include <stdio.h>

int8_t g[4];

static int hidden(void)
{
    int8_t x[1];
    int sum = 0;

    x[0] = 1;
    {
        int8_t x[8];

        x[7] = 2;
        {
            int8_t x[sizeof x], y[sizeof x];

            { int8_t x[sizeof x * 2]; x[15] = 3; sum += (int)sizeof x + x[15]; }
            x[7] = 4;
            y[0] = 0;
            sum += (int)(sizeof x + sizeof y) + x[7] + y[0];
        }
        sum += x[7];
    }
    return sum + x[0];
}

static int loops(void)
{
    int sum = 0;

    for (int i = 0; i < 2; ++i) {
        int8_t g[sizeof g + 1];

        g[4] = (int8_t)i;
        for (int8_t g[sizeof g + 1], j = 0; j < 1; ++j) {
            g[5] = 1;
            sum += (int)sizeof g + g[5];
        }
        sum += (int)sizeof g + g[4];
    }
    return sum;
}

int main(void)
{
    g[0] = 1;
    printf("%d %d %d\n", hidden(), loops(), g[0]);
    return 0;
}
