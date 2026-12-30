/* BUG-385: an element of a row of `char *` in an inlined function. */
#include <stdio.h>

char *b[2] = { "ab", "cd" };

static inline char get(char *(*p)[2]) { return (*p)[1][0]; }

int main(void)
{
    printf("%c\n", get(&b));
    return 0;
}
