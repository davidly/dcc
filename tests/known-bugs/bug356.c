/* BUG-356: an element of a row behind an array of pointers to arrays. */
#include <stdint.h>
#include <stdio.h>

int8_t m[2][2] = { { 1, 2 }, { 3, 4 } };
int8_t (*q[2])[2];

int main(void)
{
    q[1] = m;
    printf("%d\n", q[1][1][0]);
    return 0;
}
