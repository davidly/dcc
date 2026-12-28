/* BUG-273: a row of a two-dimensional array as the right operand of a comma
 * expression cannot be indexed; it is rejected with DCC-E1002. */
#include <stdio.h>

int main(void)
{
    int i = 0;
    int m[2][3] = {{1, 2, 3}, {4, 5, 6}};

    printf("%d\n", (i = 1, m[i])[2]);
    return 0;
}
