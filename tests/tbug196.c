/* A for-init union that hides an outer struct of the same name is read by its
 * own members in the condition and step (BUG-196). */
#include <stdio.h>

struct P {
    int x;
    int z;
};

union U {
    int i;
    char c[2];
};

static int f(void)
{
    int r = 0;
    struct P y;

    y.x = 1;
    y.z = 2;
    for (union U y = { 0 }; y.i < 3; y.i++)
        r += y.i;
    return r + y.x;
}

int main(void)
{
    printf("%d\n", f());
    return 0;
}
