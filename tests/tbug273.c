/* A row of a two-dimensional array as the right operand of a comma expression
 * can be indexed (BUG-273). */
#include <stdio.h>

int main(void)
{
    int i = 0;
    int m[2][3] = {{1, 2, 3}, {4, 5, 6}};

    printf("%d\n", (i = 1, m[i])[2]);
    return 0;
}
