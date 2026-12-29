/* BUG-332: pointer arithmetic on the rows of a variable-length array. */
#include <stdint.h>
#include <stdio.h>

static void rows(int16_t n)
{
    int16_t v[n][4];

    v[1][2] = 77;
    printf("%d\n", (int)(&v[2] - v));
    printf("%d\n", *(v[1] + 2));
}

int main(void)
{
    rows(5);
    return 0;
}
