/* BUG-315: a member or an element of a compound literal in a constant sizeof. */
#include <stdint.h>
#include <stdio.h>

struct A { int8_t a[4]; };

int main(void)
{
    int8_t c[sizeof (struct A){ { 1 } }.a];
    c[0] = 1;
    printf("%d %d\n", (int)sizeof c, c[0]);
    return 0;
}
