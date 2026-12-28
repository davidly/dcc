/* BUG-292: an enumeration defined inside a sizeof operand in a function that
 * also has nested blocks stops the compiler: "function has more locals than its
 * frame scan counted". */
#include <stdio.h>

static int f(int n)
{
    int r = 0;
    r += (int)sizeof(enum { C = 5 }) * 0;
    { int C = 6; r = r * 10 + C; }
    return r + n;
}

int main(void)
{
    printf("%d\n", f(1));
    return 0;
}
