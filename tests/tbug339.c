/* BUG-339: an enumerator whose value measures the name that it hides. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int8_t z[3];

static int nested(void)
{
    int8_t z[6];
    int sum = 0;

    z[5] = 1;
    {
        enum { y = sizeof z, z = y + 1, w = z + 1 } v = z;
        int8_t a[y], b[z], c[w];

        a[0] = b[0] = c[0] = 1;
        sum = (int)sizeof a * 100 + (int)sizeof b * 10 + (int)sizeof c + (int)v;
    }
    return sum + z[5];
}

static int shadow_twice(void)
{
    enum { z = 7 };

    {
        enum { y = z, z = z + 1, x = z + 1 };
        int8_t a[y], b[z], c[x];

        a[0] = b[0] = c[0] = 1;
        return (int)sizeof a * 100 + (int)sizeof b * 10 + (int)sizeof c;
    }
}

int main(void)
{
    int i;

    z[0] = 9;
    {
        enum { z = sizeof z + 1 };
        int8_t y[2], x[z];

        memset(y, 1, sizeof y);
        memset(x, 4, sizeof x);
        printf("%d %d %d %d\n", (int)z, (int)sizeof x, y[0], y[1]);
    }
    for (enum { z = sizeof z + 1 } n = 1; n < z; ++n) {
        int8_t x[z];

        x[0] = (int8_t)n;
        printf("%d %d\n", x[0], (int)sizeof x);
    }
    i = 1;
    switch (i) {
    case 1: {
        static int8_t x[2];
        struct { enum { z = sizeof z + 2 } e; int8_t a[z]; } s;

        s.e = z;
        x[0] = 5;
        printf("%d %d %d\n", (int)s.e, (int)sizeof s.a, x[0]);
        break;
    }
    }
    printf("%d %d %d\n", nested(), shadow_twice(), z[0]);
    return 0;
}
