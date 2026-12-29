/* BUG-357: an array of pointers to arrays before a variable-length array. */
#include <stdint.h>
#include <stdio.h>

int16_t f(int16_t n)
{
    int8_t (*q[2])[5];
    int8_t p[n];

    return 0;
}

int main(void)
{
    printf("%d\n", f(3));
    return 0;
}
