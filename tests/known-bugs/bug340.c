/* BUG-340: a subscript of a row behind a comma steps by a row. */
#include <stdint.h>
#include <stdio.h>

int16_t c[4] = { 1, 2, 3, 4 };
int16_t *m[2][2] = { { c, c + 1 }, { c + 2, c + 3 } };

int main(void)
{
    int16_t *(*r)[2] = m;

    printf("%d\n", *(0, *r)[1]);
    return 0;
}
