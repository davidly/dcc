/* BUG-196: a for-init declaration of a union (or struct) hides an outer local
 * of a different struct type of the same name (`struct P y; ... for (union U y
 * = { 0 }; y.i < 3; y.i++)`); the loop condition and step are typed against
 * the outer object and are rejected with DCC-E0509 "unknown struct field 'i'",
 * although the program is valid C. */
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
