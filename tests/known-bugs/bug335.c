/* BUG-335: a run-time bound that measures the array it hides. */
#include <stdint.h>
#include <stdio.h>

static int16_t size(int16_t n)
{
    int8_t x[3];

    x[0] = 1;
    {
        int8_t x[n + sizeof x];

        x[0] = 2;
        return (int16_t)sizeof x;
    }
}

int main(void)
{
    printf("%d\n", size(3));
    return 0;
}
