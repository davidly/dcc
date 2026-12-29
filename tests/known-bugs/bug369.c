/* BUG-369: at file scope a declarator after a pointer is a pointer too. */
#include <stdio.h>
char *a, b;
struct P { int x, y; } *p, v = { 1, 2 };
int main(void)
{
    a = &b;
    p = &v;
    printf("%d %d\n", (int)sizeof b, (int)(sizeof v / sizeof(int)));
    return 0;
}
