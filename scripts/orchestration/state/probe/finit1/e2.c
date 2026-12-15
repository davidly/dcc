#include <stdio.h>
#include <stdint.h>
static void d(const char *n, const void *p, int c)
{
    const int16_t *q = p; int i;
    printf("%s:", n);
    for (i = 0; i < c; ++i) printf(" %d", (int)q[i]);
    printf("\n");
}
int main(void)
{
    int16_t i3[2][2][2] = { 1, {2}, {{3}}, 4 };
    d("i3", i3, 8);
    return 0;
}
