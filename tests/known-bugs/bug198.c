/* BUG-198: a local declared through a typedef of a pointer-to-array type
 * (`typedef int16_t (*row3)[3]; row3 tr;`) is rejected with DCC-E1002: in a
 * nested block "unsupported AST statement", at function scope "unsupported
 * expression statement" at the first use. The direct declarator
 * `int16_t (*tr)[3]` in a block compiles. */
#include <stdio.h>
#include <stdint.h>

typedef int16_t (*row3)[3];

int main(void)
{
    int16_t m[2][3];
    int r = 0;

    m[0][0] = 1;
    m[0][1] = 2;
    m[0][2] = 3;
    {
        row3 tr = m;

        r += tr[0][1];
    }
    printf("%d\n", r);
    return 0;
}
