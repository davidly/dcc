/* BUG-355: sizeof of a row behind an array of pointers to arrays. */
#include <stdint.h>
#include <stdio.h>

int8_t (*q[2])[5];

int main(void)
{
    printf("%d %d\n", (int)sizeof q[1][0], (int)sizeof *q[1]);
    return 0;
}
