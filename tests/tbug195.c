/* BUG-195: a `static` with an initializer declared after a nested block that
 * declares a `static` struct (`{ { static struct P q; } static int z = 6; }`)
 * is rejected with DCC-E0905 "struct initializer list expected", although the
 * program is valid C. */
#include <stdio.h>

struct P {
    int x;
    int y;
};

static int f(int n)
{
    int r = 0;

    if (n) {
        {
            static struct P q;
            q.x = n;
            r += q.x;
        }
        static int z = 6;
        r += z;
    }
    return r;
}

int main(void)
{
    printf("%d\n", f(2));
    return 0;
}
