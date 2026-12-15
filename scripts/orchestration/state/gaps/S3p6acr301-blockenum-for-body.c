/* Parent bug (also on the S3p6a branch): a block-scope enum plus a for loop (counter declared outside, the enumerator used in the
   body) is valid C but dcc says "fatal: MIR emission is required". clang prints 42. */
#include <stdio.h>

int main(void)
{
    int r = 0, i;
    {
        enum { A2 = 7 };
        int A = A2;
        for (i = 0; i < 3; i++) r += A + A2;
    }
    printf("%d\n", r);
    return 0;
}
