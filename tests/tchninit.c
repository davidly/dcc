/* A chained assignment in the initializer of a nested declaration writes to an
 * outer array, which keeps its element size. */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    int16_t a[3], b[3];
    int16_t i;

    for (i = 0; i < 3; i++)
        a[i] = b[i] = i;
    {
        int16_t y = a[1] = 300;

        printf("%d ", y);
    }
    for (int16_t j = b[2] = 300; j > 299; j--)
        printf("%d ", j);
    printf("%d %d\n", a[1], b[2]);
    return 0;
}
