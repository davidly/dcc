/* Steps over the rows of a local array from the address of a row (BUG-338). */
#include <stdint.h>
#include <stdio.h>

static void words(int i)
{
    int16_t m[3][2] = { { 1, 2 }, { 3, 4 }, { 5, 6 } };

    printf("%d %d %d", (&m[0])[1][0], *(&*m)[2], **(&m[i] + 1));
    (&m[i])[1][1] = 9;
    printf(" %d %d\n", m[2][1], *(*(&m[2] - i) + 1));
}

static void cubes(int i)
{
    int32_t q[2][3][4];
    int16_t k;

    for (k = 0; k < 24; k++)
        q[k / 12][k / 4 % 3][k % 4] = k * 10000L;
    printf("%ld %ld", (long)(&q[0])[1][2][3], (long)*(*(&q[i][0] + 1) + 2));
    printf(" %ld %ld", (long)(&q[0][1])[1][2], (long)(&(&q[0])[1])[0][1][2]);
    printf(" %ld\n", (long)(*(&q[0] + i))[2][1]);
}

int main(void)
{
    words(1);
    cubes(1);
    return 0;
}
