#include <stdio.h>
#include <stdint.h>

/* Pointer arithmetic on block-scope objects has the types of their
 * declarations: differences count elements, a subscript may be a member with
 * the array on its right, and a row of a table decays to its element type. */

struct B { int16_t i; int32_t v[4]; };

static int32_t differences(int k)
{
    if (k) {
        int32_t la[6];
        int32_t *q = la + k;
        int32_t *r = &la[5];

        printf("%d %d %d\n", (int)((q - la) + 1), (int)(1 + (r - q)),
               (int)((r - la) * 2));
        return (int32_t)(q - la) + 70000L;
    }
    return 0;
}

static int32_t reversed(int k)
{
    if (k) {
        struct B b = { 7, { 10, 70001L, 70002L, 70003L } };
        struct B *pb = &b;

        printf("%ld %ld\n", (long)(k + 0)[b.v], (long)(k + 1)[pb->v]);
        (k + 2)[b.v] += 5;
        return 3[pb->v] + b.i;
    }
    return 0;
}

static int32_t rows(int k, int j)
{
    int32_t t[4][3];
    int32_t (*rp)[3] = t + 2;
    int x, y;

    for (x = 0; x < 4; x++)
        for (y = 0; y < 3; y++)
            t[x][y] = 100000L * x + y;
    printf("%ld %ld\n", (long)*(t[1] + k), (long)*(rp[0] + j));
    *(t[3] + j) = 5;
    return (*(t + 1))[k] + t[3][j];
}

/* A member name is not a declaration in the enclosing block. */
static int members(int k)
{
    int sum = 0;

    if (k) {
        int a[2] = { 40, 50 };
        {
            enum { c = 2, l = 3 };
            struct { int8_t c; int l; } s = { 5, 600 };

            sum = s.c + s.l + c * l + a[1];
        }
    }
    return sum;
}

int main(void)
{
    printf("%ld\n", (long)differences(2));
    printf("%ld\n", (long)reversed(1));
    printf("%ld\n", (long)rows(2, 1));
    printf("%d\n", members(1));
    return 0;
}
