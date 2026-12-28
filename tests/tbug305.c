/* BUG-305: a member of a struct in a function whose bound measures a local. */
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    int16_t a[3];
    struct F { int8_t m[sizeof a]; int8_t k; } f;

    a[0] = 1;
    f.k = 7;
    f.m[5] = 8;
    printf("%d %d %d\n", (int)sizeof f.m, f.k, f.m[5]);
    {
        struct S {
            int8_t m[sizeof a];
            struct Q { int8_t w[sizeof a]; int8_t e; } q;
            enum { X = 3 } e;
        } z;
        union U { int8_t m[sizeof a]; struct { int8_t p, q[sizeof a]; }; } u;

        z.m[5] = 4;
        z.q.w[5] = 6;
        z.q.e = 5;
        z.e = X;
        u.q[5] = 9;
        u.p = 2;
        printf("%d %d %d %d %d %d\n", (int)sizeof z.m, (int)sizeof z.q.w, z.m[5], z.q.w[5], z.q.e, (int)z.e);
        printf("%d %d %d %d\n", (int)sizeof u.m, (int)sizeof u.q, u.q[5], u.m[0]);
    }
    return 0;
}
