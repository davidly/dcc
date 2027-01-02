/* BUG-449: a typedef of an array of unknown length for a local. */
#include <stdint.h>
#include <stdio.h>

typedef int16_t V[];

int main(void)
{
    V v = { 1, 2, 3 };
    static V u = { 7, 8 };

    printf("%d %d %d\n", v[2], u[1], (int)(sizeof v / sizeof v[0]));
    return 0;
}
