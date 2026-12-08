/* BUG-205: a function-scope `static` hidden by a for-init data pointer of the
 * same name (`static int r; for (int *r = b + 3; ...)`) is miscompiled: the
 * loop reads the wrong object and the output differs from a host compiler.
 * The result depends on the layout (some static array and struct shapes
 * happen to work). */
#include <stdio.h>

int b[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };

int main(void)
{
    int cnt = 0;
    static int r = 9;

    for (int *r = b + 3; r < b + 5; r++)
        cnt += *r;
    printf("%d %d\n", cnt, r);
    return 0;
}
