/* BUG-106: a row of a two-dimensional array member passed as a call argument
 * is rejected (DCC-E1002 "unsupported expression statement"). Printing the
 * elements one by one works. */
#include <stdio.h>

struct M {
    char m[2][3];
    int x;
};

struct M t = { {{'a', 'b', 0}, {'c', 'd', 0}}, 7 };

int main(void)
{
    printf("%s\n", t.m[0]);
    return 0;
}
