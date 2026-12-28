/* BUG-309: a static assertion, a typedef or an enum of a nested block that
 * mentions an object, or has many names, does not hide it. */
#include <stdint.h>
#include <stdio.h>

int16_t hide = 7;

int main(void)
{
    {
        int32_t x[5];
        enum { A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R };
        x[1] = R;
        printf("%d %d %d\n", (int)sizeof x, (int)sizeof x[0], (int)x[1]);
    }
    {
        int8_t buf[6];
        _Static_assert(sizeof buf / sizeof buf[0] == 6, "x");
        buf[5] = 4;
        printf("%d %d %d\n", (int)sizeof buf, (int)(sizeof buf / sizeof buf[0]), buf[5]);
    }
    {
        int32_t y = 5;
        typedef enum { S = 1, T = sizeof y, U } V;
        V v = U;
        y += v;
        printf("%d %d\n", (int)sizeof y, (int)y);
    }
    {
        char v[4];
        enum { W = sizeof v[0], X = sizeof v };
        v[1] = 3;
        if (v[1])
            printf("%d %d %d\n", v[1], W, X);
    }
    {
        enum { hide = 9, other };
        int8_t z[hide];
        z[8] = other;
        printf("%d %d %d\n", hide, (int)sizeof z, z[8]);
        { typedef enum { hide = 3 } T; T t = hide; printf("%d\n", (int)t); }
    }
    {
        int8_t q[5];
        _Static_assert(sizeof(struct Q { int8_t a; }) == 1 && sizeof q == 5, "q");
        q[1] = 3;
        printf("%d %d\n", (int)sizeof q, q[1]);
    }
    printf("%d\n", hide);
    return 0;
}
