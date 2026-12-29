/* BUG-366: an array of pointers to a function type from a typedef is rejected. */
#include <stdio.h>
typedef int Fn(int);
static int inc(int x) { return x + 1; }
static int twice(int x) { return x * 2; }
Fn *table[] = { inc, twice };
int main(void)
{
    printf("%d %d\n", table[0](3), table[1](3));
    return 0;
}
