/* A negative difference of byte pointers, one of them behind `?:`, is
 * widened to long as an unsigned number. */
#include <stdio.h>
#include <stdint.h>

int main(void)
{
    int8_t v[3][3] = { { 0 } };
    int16_t i = 1;

    printf("%ld\n", (long)(v[1] - (i ? v : v)[2]));
    return 0;
}
