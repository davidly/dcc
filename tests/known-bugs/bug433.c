#include <stdint.h>
#include <stdio.h>

int16_t x = 1;
int16_t y = 2;
void *v[2][3];

static int16_t sum(void *p[][3])
{
    return *(int16_t *)p[1][2] + *(int16_t *)p[0][1];
}

int main(void)
{
    v[0][1] = &x;
    v[1][2] = &y;
    printf("%d\n", sum(v));
    return 0;
}
