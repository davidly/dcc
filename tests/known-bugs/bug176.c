/* BUG-176: in a nested block, a use of a pointer-to-array local through a
 * parenthesised pointer sum (`(pp + 1)[0][1][1]`) is rejected with DCC-E1002
 * "unsupported AST statement"; the same code at function scope compiles. */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    int i, j;

    {
        int16_t pa[2][2][3];
        int16_t (*pp)[2][3] = pa;

        for (i = 0; i < 2; i++)
            for (j = 0; j < 3; j++)
                pa[i][1][j] = (int16_t)(i * 100 + j);
        printf("%d\n", pp[1][1][2] + (pp + 1)[0][1][1]);
    }
    return 0;
}
