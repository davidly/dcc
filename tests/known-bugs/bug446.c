/* BUG-446: a pointer to an array of pointers to arrays, without a typedef. */
#include <stdint.h>
#include <stdio.h>

int16_t a[2][2] = { { 1, 2 }, { 3, 4 } };
int16_t (*t[2])[2] = { a, a + 1 };

int main(void)
{
    int16_t (*(*v)[2])[2] = &t;

    printf("%d\n", (*(*v)[1])[1]);
    return 0;
}
