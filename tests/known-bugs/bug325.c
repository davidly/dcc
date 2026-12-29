/* BUG-325: declarators of a pointer to a function pointer, of a two-dimensional
 * array of function pointers, and of a variable-length one. */
#include <stdint.h>
#include <stdio.h>

int16_t dbl(int16_t a) { return (int16_t)(a * 2); }
int16_t (*f[2][2])(int16_t) = { { dbl, dbl }, { dbl, dbl } };

int main(void)
{
    int n = 2;
    int16_t (**q)(int16_t) = f[1];
    int16_t (*v[n])(int16_t);

    v[1] = *q;
    printf("%d %d\n", f[1][0](5), v[1](6));
    return 0;
}
