/* BUG-396: dccpeep deletes the initialising stores of an array when an unused
 * struct, union or array local comes before it. main() fills the stack, so
 * that the missing stores show. */
#include <stdio.h>

struct R { char c[20]; };

int last(void)
{
    struct R unused;
    int a[14] = { 1, 2, 3, 4 }, *p = a;

    return p[13];
}

int five(void) { return 5; }

int main(void)
{
    char fill[90];
    int i;

    for (i = 0; i < 90; i++)
        fill[i] = 9;
    printf("%d ", fill[five()]);
    printf("%d\n", last());
    return 0;
}
