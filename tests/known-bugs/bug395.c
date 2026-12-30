/* BUG-395: a call through `*` of a sum of the address of a function pointer. */
#include <stdio.h>

typedef int (*F)(int);
int up(int x) { return x + 1; }

int main(void)
{
    F f = up;
    int k = 0;

    printf("%d\n", (*(&f + k))(9));
    return 0;
}
