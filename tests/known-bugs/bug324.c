/* BUG-324: a member through the value of an assignment to an element or `*`. */
#include <stdint.h>
#include <stdio.h>

struct P { int16_t b; } y = { 20 }, *t[2];

int main(void)
{
    printf("%d", (t[1] = &y)->b);
    printf(" %d\n", (*t = &y)->b);
    return 0;
}
