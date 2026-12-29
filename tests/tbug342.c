/* BUG-342: a member that measures the name that the struct's object hides. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int8_t z[3];

int main(void)
{
    int8_t x[6];

    x[0] = 1;
    {
        struct T { int8_t q[sizeof z]; } z[2], w;
        int8_t guard[2] = { 7, 8 };

        memset(z, 1, sizeof z);
        memset(&w, 2, sizeof w);
        printf("%d %d %d %d\n", (int)sizeof z, (int)sizeof w, guard[0], guard[1]);
    }
    {
        struct { int8_t q[sizeof x]; } y, x = { { 1, 2, 3, 4, 5, 6 } };

        y.q[5] = 9;
        printf("%d %d %d\n", (int)sizeof y, x.q[5], y.q[5]);
    }
    {
        static union { int8_t q[sizeof z + 1]; int8_t b; } z;

        z.b = 5;
        printf("%d %d\n", (int)sizeof z, z.q[0]);
    }
    for (struct { int8_t q[sizeof z * 2]; int8_t i; } z = { { 1 }, 0 }; z.i < 2; ++z.i)
        printf("%d %d\n", (int)sizeof z.q, z.i);
    printf("%d %d\n", (int)sizeof z, x[0]);
    return 0;
}
