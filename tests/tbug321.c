/* `&*a` of an array is a pointer to its first element (BUG-321). */
#include <stdint.h>
#include <stdio.h>

int8_t c[3] = { 5, 6, 7 };
int16_t w = 300, *i[2] = { &w, &w };

static void first(void)
{
    int8_t *q = &*c, k[2];
    int16_t **r = &*i, z[2];
    int16_t *p = &*z;

    z[0] = 77;
    k[0] = 8;
    printf("%d %d %d %d", *q, **r, *p, *&*k);
    *q = 9;
    *p += 1;
    printf(" %d %d\n", c[0], z[0]);
}

int main(void)
{
    first();
    return 0;
}
