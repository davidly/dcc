/* BUG-206: in a `switch`, a case block that declares a `static` with an
 * initializer followed by a later case block that declares a `static` array
 * (`case 0: { static int g = 7; } default: { static int w[2]; }`) is rejected
 * with DCC-E0906 "array initializer list expected" at the first initializer,
 * although the program is valid C. */
#include <stdio.h>

static int sink;

static int f(int k)
{
    switch (k) {
    case 0:
        {
            static int g = 7;
            sink = g;
        }
        break;
    default:
        {
            static int w[2];
            sink += w[1];
        }
    }
    return sink;
}

int main(void)
{
    int a = f(0);
    int b = f(1);

    printf("%d %d\n", a, b);
    return 0;
}
