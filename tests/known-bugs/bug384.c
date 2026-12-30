/* BUG-384: a row of structs passed to a function without a prototype. */
#include <stdint.h>
#include <stdio.h>

struct P { int16_t x, y; };
struct P b[2][2] = { { { 1, 2 }, { 3, 4 } }, { { 5, 6 }, { 7, 8 } } };

int get(p)
    struct P *p;
{
    return p->y;
}

int main(void)
{
    printf("%d\n", get(b[1]));
    return 0;
}
