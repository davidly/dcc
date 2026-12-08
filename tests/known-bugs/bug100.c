/* BUG-100: a braced string initializer of a one-dimensional char array is
 * ignored. The local array, the static local array and the compound literal
 * all hold garbage, and the extent of the unsized literal is 1 instead of 5. */
#include <stdio.h>
#include <stdint.h>

int main(void)
{
    char s[5] = {"abcd"};
    static char t[5] = {"wxyz"};
    char *p = (char[5]){"wxyz"};
    char *q = (char[]){"abcd"};

    printf("%s\n", s);
    printf("%s\n", t);
    printf("%s\n", p);
    printf("%s\n", q);
    printf("%d\n", (int)sizeof((char[]){"abcd"}));
    return 0;
}
