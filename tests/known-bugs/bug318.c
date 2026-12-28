/* BUG-318: sizeof of `*` of a pointer to an array that is not a plain name. */
#include <stdint.h>
#include <stdio.h>

struct S { int8_t (*q)[5]; } s;

int main(void)
{
    printf("%d\n", (int)sizeof *s.q);
    return 0;
}
