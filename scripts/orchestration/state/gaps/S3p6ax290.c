/* S3p6ax290: frame under-allocated (ld hl,-6 for 10 bytes of locals) when a for body that
 * declares a static and a string-initialised local array sits under a block-scope enum that
 * hides the loop variable's name. Expected 629 (clang), dcc 293. Pre-existing: also at dfc5696d
 * (before S3p1) and at f66c3600; not fixed by the S3p1 record answer. Tagblock barrier class. */
#include <stdio.h>
static int g(int n)
{
    int acc = 0;
    {
        enum { v = 2 };
        for (int v = 0; v < n; v++) {
            static char cb[4] = "abc";
            char loc[] = "inner";
            acc += cb[v] + loc[1] + v;
        }
        acc += v;
    }
    return acc;
}
int main(void)
{
    printf("%d\n", g(3));
    return 0;
}
