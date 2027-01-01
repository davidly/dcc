/* Rows of a variable-length array with more than one dimension (BUG-332):
 * `*`, `+`, `-`, `&` and comparisons of a row step by the size of the row. */
#include <stdio.h>
#include <stdint.h>

char s[16];

void numbers(int n)
{
    int16_t v[n][4];
    int16_t (*row)[4];
    int i, j;

    for (i = 0; i < n; i++)
        for (j = 0; j < 4; j++)
            v[i][j] = 10 * i + j;
    printf("%d %d", (int)(&v[2] - v), (int)(&v[2][1] - v[1]));
    printf(" %d %d %d", *(v[1] + 2), *(*(v + 2) + 3), *v[1]);
    printf(" %d %d %d", **v, **(v + 1), (*(v + 2))[1]);
    row = v + 1;
    row++;
    printf(" %d %d", (*row)[3], (int)(row - v));
    *(v[1] + 1) += 5;
    (**v)++;
    printf(" %d %d %d\n", v[1][1], v[0][0], (int)sizeof *v);
}

void pointers(int n)
{
    char *m[n][2];
    void *u[n][3];

    m[0][0] = s + 1;
    m[0][1] = s + 2;
    m[1][0] = s + 3;
    m[1][1] = s + 4;
    printf("%d %d %d", (int)(**m - s), (int)(*m[1] - s),
           (int)(*(*(m + 1) + 1) - s));
    **m = s + 6;
    *m[1] += 2;
    **m[1] = 42;
    (*m[1])++;
    printf(" %d %d %d", (int)(m[0][0] - s), (int)(m[1][0] - s), s[5]);
    u[1][0] = s + 9;
    *u[0] = *u[1];
    printf(" %d %d\n", (int)((char *)**u - s), **u == *u[1]);
}

void cube(int n)
{
    int32_t v[n][2][3];
    int i;

    for (i = 0; i < 6 * n; i++)
        v[i / 6][i / 3 % 2][i % 3] = i * 100000L;
    printf("%ld %ld %ld", (long)***v, (long)**v[1], (long)*v[1][1]);
    printf(" %ld %ld", (long)*(*(*(v + 1) + 1) + 2), (long)(*v[1])[2]);
    printf(" %d %d\n", (int)(v[1] - *v), (int)(&v[1][1] - v[0]));
}

int main(void)
{
    numbers(3);
    pointers(2);
    cube(2);
    return 0;
}
