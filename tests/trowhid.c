/* A row pointer or array of a nested block that hides an outer one of another
 * element type is read, stored and stepped with its own type. */
#include <stdint.h>
#include <stdio.h>

int16_t h2[3][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 }, { 9, 10, 11, 12 } };
int32_t h4[3][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 }, { 9, 10, 11, 12 } };
int8_t gm = 103;
int16_t k = 1;

int main(void)
{
    int32_t (*x)[4] = h4;
    uint16_t y[2][2] = { { 99, 99 }, { 99, 99 } };

    {
        int16_t (*x)[4] = h2;

        printf("%ld %ld\n", (long)((int32_t)x[1][k] * 3), (long)((int32_t)(*x)[k] * 3));
        (*(x + 1))[k] = 60;
        x[2][k] = 61;
        (*x)[k] = 62;
    }
    printf("%d %d %d %d %d %d\n", h2[0][1], h2[0][2], h2[1][1], h2[1][2], h2[2][1], h2[2][2]);
    {
        int16_t (*z)[4] = h2;

        {
            int32_t (*z)[4] = h4;

            z[1][k] = 70000;
            (*z)[k] = -70000;
        }
        printf("%ld %ld %d\n", (long)h4[1][1], (long)h4[0][1], (*z)[0]);
    }
    {
        int8_t y[2][2] = { { 99, 99 }, { 99, 99 } };

        printf("%d\n", (int)(y[1][1] *= gm));
        printf("%d %d\n", (int)(y[0][1] += 100), (y[k][0] -= 120) < 0);
        if ((y[0][0] *= gm) < 5)
            printf("less\n");
    }
    printf("%d %ld\n", y[1][1], (long)(*x)[0]);
    return 0;
}
