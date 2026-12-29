/* Rows in differences, conditionals and stepped store targets. */
#include <stdint.h>
#include <stdio.h>

int16_t a[5][3] = { { 0, 1, 2 }, { 10, 11, 12 }, { 20, 21, 22 }, { 30, 31, 32 }, { 40, 41, 42 } };
int32_t l[3][2] = { { 1, 2 }, { 3, 4 }, { 5, 6 } };
uint8_t b[3][4] = { { 1, 2, 3, 4 }, { 5, 6, 7, 8 }, { 9, 10, 11, 12 } };
int16_t c[2][2][3];
int16_t (*gp)[3] = a + 3;

int main(void)
{
    int16_t (*p)[3] = a, (*q)[3] = a;
    int32_t (*lp)[2] = l;
    uint8_t (*bp)[4] = b;
    int16_t (*cp)[2][3] = c;
    int16_t i = 1, y;

    printf("%d %d\n", (*(((p + 1) - q) + p))[1], *(*(((p + i) - q) + a) + 2));
    printf("%d\n", *(((a[1] + 2) - a[1]) + a[2]));
    printf("%d %d %d\n", (i ? a : a + 1)[1][2], (i ? a + 1 : p)[i][0], (int)sizeof(1[a]));
    (*p++)[0] = 7;
    (*p++)[1] += 5;
    (*--p)[2] = 9;
    printf("%d %d %d %d\n", a[0][0], a[1][1], a[1][2], (int)(p - a));
    (*(p += 2))[i] = 8;
    (p -= 1)[1][2]++;
#ifdef DCC_HOST_VALIDATE_PRELUDE_H
    int row = (int)(p - a);
    printf("%d %d %d %d\n", a[3][1], a[3][2], row, (p += 2)[0][1]);
#else
    printf("%d %d %d %d\n", a[3][1], a[3][2], (int)(p - a), (p += 2)[0][1]);
#endif
    (*lp++)[1] = 70000;
    (*lp++)[0] -= 5;
    printf("%ld %ld %d\n", (long)l[0][1], (long)l[1][0], (int)(lp - l));
    (*bp++)[i] = 200;
    (*++bp)[3] *= 20;
    printf("%d %d\n", b[0][1], b[2][3]);
    (*cp++)[1][2] = 44;
    (*cp)[i][0] = 55;
    printf("%d %d %d\n", c[0][1][2], c[1][1][0], (int)(cp - c));
    {
        int16_t (*np)[3] = a;

        (*np++)[2] = -3;
        (*(np += 1))[0] = -4;
        printf("%d %d %d\n", a[0][2], a[2][0], 1[np][1]);
    }
    (i ? q : p)[1][1] = 66;
    (y = 5, q)[1][0] = 67;
    printf("%d %d %d\n", a[1][1], (*(q + 1))[0], y);
    printf("%d %d\n", (int)(gp - a), (*gp)[2]);
    gp--;
    printf("%d\n", (int)(gp - a));
    return 0;
}
