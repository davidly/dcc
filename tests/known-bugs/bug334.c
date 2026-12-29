/* BUG-334: a bound that measures an array of a nested block that it hides. */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    int8_t x[1];

    x[0] = 1;
    {
        int8_t x[8];

        x[0] = 2;
        {
            int8_t x[sizeof x];

            x[0] = 3;
            printf("%d\n", (int)sizeof x);
        }
    }
    return 0;
}
