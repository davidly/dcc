/* BUG-336: the difference of struct pointers read through a pointer to an array. */
#include <stdint.h>
#include <stdio.h>

struct P { int8_t a[6]; } g[3];
struct P *t[2] = { g, g + 2 };

int main(void)
{
    struct P *(*r)[2] = &t;

    printf("%d\n", (int)((*r)[1] - g));
    return 0;
}
