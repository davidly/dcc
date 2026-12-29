/* BUG-337: an element through a step of a pointer to an array of pointers. */
#include <stdint.h>
#include <stdio.h>

int16_t c[4] = { 1, 2, 3, 4 };
int16_t *m[2][2] = { { c, c + 1 }, { c + 2, c + 3 } };

int main(void)
{
    int16_t *(*r)[2] = m;
    int16_t *p;

    p = **++r;
    printf("%d\n", *p);
    return 0;
}
