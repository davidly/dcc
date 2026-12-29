/* BUG-348: a difference of two pointers to elements, one stepped from a row. */
#include <stdint.h>
#include <stdio.h>

int8_t m[2][2];

int main(void)
{
    printf("%d %d\n", (int)(((&m[1])[0] + 1) - (int8_t *)m),
           (int)((*(&m[1]) + 1) - &m[0][0]));
    return 0;
}
