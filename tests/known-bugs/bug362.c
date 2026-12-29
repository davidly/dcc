/* BUG-362: a two-dimensional array of function pointers is rejected. */
#include <stdio.h>
static int inc(int a) { return a + 1; }
static int twice(int a) { return a * 2; }
static int (*grid[2][2])(int) = { { inc, twice }, { twice, inc } };
int main(void)
{
    printf("%d %d %d\n", grid[0][1](20), grid[1][1](20), (int)(sizeof grid / sizeof grid[0]));
    return 0;
}
