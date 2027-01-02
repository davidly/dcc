/* BUG-351: sizeof of an element behind an array of pointers. */
#include <stdint.h>
#include <stdio.h>

struct six { int8_t a[6]; };

int32_t *t[2];
int8_t *p[2];
uint8_t x[3];
int32_t y[3];
struct six s[2];
uint8_t (*u[2])[] = { &x, &x };
int32_t (*w[2])[] = { &y, &y };
struct six (*g[2])[] = { &s, &s };
uint8_t (*k[2])[3] = { &x, &x };

int main(void)
{
    uint8_t (*l[2])[];
    int32_t *m[2][3];

    l[1] = &x;
    printf("%d %d\n", (int)sizeof t[1][0], (int)sizeof p[1][0]);
    printf("%d %d %d\n", (int)sizeof (*u[1])[1], (int)sizeof **u[0], (int)sizeof (*l[1])[1]);
    printf("%d %d %d\n", (int)sizeof (*w[1])[1], (int)sizeof **w[0], (int)sizeof (*g[1])[1]);
    printf("%d %d\n", (int)sizeof (*k[1])[1], (int)sizeof *k[1]);
    printf("%d %d\n", (int)sizeof m[1][2][0], (int)(sizeof m[1] / sizeof(char *)));
    return 0;
}
