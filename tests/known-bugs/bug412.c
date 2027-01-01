/* A local name in parentheses is rejected. */
#include <stdio.h>
#include <stdint.h>

int main(void)
{
    int16_t (x);

    x = 5;
    printf("%d\n", x);
    return 0;
}
