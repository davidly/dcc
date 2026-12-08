/* BUG-161: at file scope the last row of an array with an omitted outer
 * dimension is not zero-padded when a designator names only part of it.
 * `a[][2] = { [1][0] = 3 }` is 8 bytes, but only 6 are emitted, so a[1][1]
 * reads the first element of the next object. */
#include <stdio.h>
#include <stdint.h>

int16_t a[][2] = { [1][0] = 3 };
int16_t b[2] = { 7, 8 };

int main(void)
{
    printf("%d %d %d\n", (int)sizeof(a), (int)a[1][0], (int)a[1][1]);
    printf("%d %d\n", (int)b[0], (int)b[1]);
    return 0;
}
