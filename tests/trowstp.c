/* Steps of a pointer to a row, rows reached through a sum, and rows as the
 * operands of a comma, a conditional and a difference. */
#include <stdint.h>
#include <stdio.h>

int16_t gm[4][3];
int32_t gc[2][3][2];

static int16_t third(int16_t (*q)[3])
{
    q++;
    ++q;
    return (*q)[1];
}

int main(void)
{
    int16_t m[4][3];
    int16_t (*rp)[3] = m;
    int16_t (*sp)[3];
    int32_t (*cp)[3][2] = gc;
    int8_t i, j;

    for (i = 0; i < 4; ++i)
        for (j = 0; j < 3; ++j) {
            m[i][j] = (int16_t)(i * 10 + j);
            gm[i][j] = (int16_t)(500 + i * 10 + j);
        }
    for (i = 0; i < 2; ++i)
        for (j = 0; j < 3; ++j) {
            gc[i][j][0] = i * 100000L + j;
            gc[i][j][1] = i * 100000L + j + 50;
        }
    rp++;
    printf("%d %d\n", (*rp)[2], **rp);
    ++rp;
    printf("%d %d\n", (*rp)[2], rp[1][0]);
    rp--;
    i = (int8_t)(*rp++)[1];
    printf("%d %d\n", i, (*rp)[1]);
    rp += 1;
    printf("%d %d\n", (*rp)[0], (int)(rp - m));
    rp -= 2;
    printf("%d %d\n", (*rp)[0], (int)(m + 3 - rp));
    cp++;
    printf("%ld %ld %ld\n", (long)(*cp)[2][1], (long)cp[-1][1][0],
           (long)***cp);
    printf("%d\n", third(gm));
    i = 1;
    printf("%d\n", (i = 2, m[i])[2]);
    printf("%d\n", (i > 1 ? m[3] : gm[0])[1]);
    printf("%d %d %d\n", *m[1], *(m[2] + i), *(i + gm[1]));
    printf("%d %d %d\n", ((m + 1)[1])[2], (*(gm + i))[0], *(*(m + 3) + 1 - i));
    printf("%d %d %d\n", (int)(&m[2][1] - m[1]), (int)((gm[2] + i) - gm[0]),
           (int)(m[3] - m[1]));
    {
        int16_t b[4][3];
        int16_t (*bp)[3] = b + 1;

        for (i = 0; i < 4; ++i)
            for (j = 0; j < 3; ++j)
                b[i][j] = (int16_t)(200 + i * 10 + j);
        i = 1;
        sp = bp++;
        printf("%d %d %d\n", (*bp)[2], **sp, (int)(bp - b));
        printf("%d\n", (i = 3, b[i])[1]);
        printf("%d\n", (i ? b[2] : gm[1])[2]);
        printf("%d %d %d\n", *b[1], *(b[2] + 1), (*(bp + 1))[1]);
        printf("%d %d\n", (int)(&b[3][2] - b[1]), (int)(b[3] - b[1]));
        bp -= 2;
        printf("%d %d\n", **bp, (*(bp + i))[i - 1]);
    }
    return 0;
}
