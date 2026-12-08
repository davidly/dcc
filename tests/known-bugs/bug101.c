/* BUG-101: sizeof of a compound literal in a file-scope initializer is a
 * parse error ("unsupported sizeof expression"). The same expression inside a
 * function is accepted. */
#include <stdio.h>
#include <stdint.h>

struct T {
    int32_t a;
    int32_t b;
};

static int n = sizeof((struct T[3]){ {1, 2}, {3, 4}, {5, 6} });

int main(void)
{
    printf("%d\n", n);
    return 0;
}
